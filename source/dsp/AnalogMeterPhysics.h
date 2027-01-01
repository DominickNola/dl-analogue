#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace dl_analogue {

enum class MeterMode : int {
    VU = 0,      // Authentic ANSI C16.5 / IEC 60268-17 (300 ms rise/fall, ~1.25% overshoot)
    VUFast = 1,  // Snappy studio VU (150 ms rise/fall)
    PPM = 2      // Broadcast Peak Programme Meter (10 ms attack, 1.7 s / 20 dB fallback)
};

enum class LineUpMode : int {
    Plus4dBu = 0,   // Standard pro console (+4 dBu)
    ZeroDBu = 1,    // Broadcast / EBU (0 dBu)
    Plus6dBu = 2,   // German / ARD (+6 dBu)
    Minus10dBV = 3  // Semi-pro (-10 dBV)
};

enum class ChannelRouting : int {
    Stereo = 0,   // L / R
    MidSide = 1,  // M / S
    MonoSum = 2   // (L + R) / sqrt(2) shown on both meters
};

enum class PeakHoldMode : int {
    Auto2s = 0,   // Holds peak 2.0 s then glides smoothly down
    Infinite = 1, // Latches peak until user clicks reset
    Off = 2       // Hide red peak needle
};

/**
 * Pure C++20 physically modeled D'Arsonval moving-coil VU meter channel.
 *
 * Physics:
 *   Full-wave rectifier (scaled by sine form factor pi / (2 * sqrt(2)) so a steady
 *   1 kHz sine at refDbFS RMS drives the coil to exactly 1.000 == 0.0 VU == 100%)
 *   feeding a 2nd-order damped harmonic oscillator:
 *       x'' + 2 * zeta * omega_n * x' + omega_n^2 * x = omega_n^2 * u(t)
 *   with soft mechanical end-stop restitution at 0.0 and +3.3 VU (1.46 linear).
 *
 * All per-sample math is branch-light, allocation-free, and sample-rate invariant
 * from 44.1 kHz to 384 kHz.
 */
class AnalogMeterChannel {
public:
    static constexpr double kPi = 3.14159265358979323846;
    static constexpr double kSineFormFactor = 1.11072073453959156175; // pi / (2 * sqrt(2))
    static constexpr double kPlus3VuLinear = 1.4125375446227544;      // 10^(+3 / 20)
    static constexpr double kMaxStopLinear = 1.465;                   // Mechanical rubber bumper slightly past +3 VU
    static constexpr double kCoilSatCeiling = 2.25;                   // Magnetic saturation ceiling (~+7 VU)
    static constexpr double kMinDisplayDb = -40.0;

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(8000.0, sampleRate);
        dt_ = 1.0 / sampleRate_;
        updateModeConstants();
        reset();
    }

    void reset() noexcept {
        coilPos_ = 0.0;
        coilVel_ = 0.0;
        ppmEnvelope_ = 0.0;
        peakNeedleLinear_ = 0.0;
        peakHoldSamples_ = 0;
        maxVuDb_ = kMinDisplayDb;
        hasMax_ = false;
        overloadLed_ = 0.0;
        overloadHoldSamples_ = 0;
        digitalClipped_ = false;
    }

    void resetPeaks() noexcept {
        peakNeedleLinear_ = coilPos_;
        peakHoldSamples_ = 0;
        maxVuDb_ = currentVuDb();
        hasMax_ = (coilPos_ > 1e-4);
        overloadLed_ = 0.0;
        overloadHoldSamples_ = 0;
        digitalClipped_ = false;
    }

    void setReferenceDbFS(double refDbFS) noexcept {
        if (!std::isfinite(refDbFS)) {
            refDbFS = -18.0;
        }
        refDbFS_ = std::clamp(refDbFS, -30.0, -3.0);
        refRmsLinear_ = std::pow(10.0, refDbFS_ / 20.0);
        invRefGain_ = kSineFormFactor / refRmsLinear_;
        invPeakRefGain_ = 1.0 / (refRmsLinear_ * 1.4142135623730951); // 0 VU sine peak -> 1.0
    }

    void setMode(MeterMode mode) noexcept {
        if (mode_ != mode) {
            mode_ = mode;
            updateModeConstants();
        }
    }

    void setPeakHoldMode(PeakHoldMode holdMode) noexcept {
        peakHoldMode_ = holdMode;
    }

    inline void processSample(float sample) noexcept {
        // Untrusted input: a NaN/Inf from an upstream plug-in must never poison the
        // oscillator state (it would freeze the needle until reload). Non-finite
        // samples drive the coil with silence but still light the overload LED.
        const bool nonFinite = !std::isfinite(sample);
        const double absSample = nonFinite ? 0.0 : std::abs(static_cast<double>(sample));

        // 1. Full-wave rectifier drive normalized so 1 kHz sine at refDbFS RMS => mean 1.0 (0 VU)
        double rectDrive = absSample * invRefGain_;

        // Gentle copper-oxide diode knee near absolute silence & magnetic saturation ceiling
        if (rectDrive > kCoilSatCeiling) {
            const double excess = rectDrive - kCoilSatCeiling;
            rectDrive = kCoilSatCeiling + 0.25 * std::tanh(excess);
        }

        // 2. Primary needle mechanics
        if (mode_ == MeterMode::PPM) {
            // Broadcast PPM: fast 10 ms attack, slow logarithmic ~1.7 s per 20 dB release
            const double peakDrive = absSample * invPeakRefGain_;
            if (peakDrive > ppmEnvelope_) {
                ppmEnvelope_ += ppmAttackCoeff_ * (peakDrive - ppmEnvelope_);
            } else {
                ppmEnvelope_ *= ppmReleaseMult_;
            }
            // Light mechanical inertia smoothing (omega_n = 55 rad/s, critically damped)
            const double accel = ppmCoilOmegaSq_ * (std::min(ppmEnvelope_, kMaxStopLinear) - coilPos_)
                               - ppmCoilTwoZetaOmega_ * coilVel_;
            coilVel_ += accel * dt_;
            coilPos_ += coilVel_ * dt_;
        } else {
            // True 2nd-order D'Arsonval damped harmonic oscillator
            const double accel = omegaSq_ * (rectDrive - coilPos_) - twoZetaOmega_ * coilVel_;
            coilVel_ += accel * dt_;
            coilPos_ += coilVel_ * dt_;
        }

        // Self-heal if the state ever becomes non-finite (belt and braces)
        if (!std::isfinite(coilPos_) || !std::isfinite(coilVel_) || !std::isfinite(ppmEnvelope_)) {
            coilPos_ = 0.0;
            coilVel_ = 0.0;
            ppmEnvelope_ = 0.0;
            peakNeedleLinear_ = 0.0;
        }

        // Soft physical end-stops with realistic slight rubber-bumper rebound
        if (coilPos_ < 0.0) {
            coilPos_ = 0.0;
            if (coilVel_ < 0.0) {
                coilVel_ = -coilVel_ * 0.12;
            }
        } else if (coilPos_ > kMaxStopLinear) {
            coilPos_ = kMaxStopLinear;
            if (coilVel_ > 0.0) {
                coilVel_ = -coilVel_ * 0.18;
            }
        }

        // 3. Secondary thin red Peak/Hold needle (tracks VU/PPM needle peak, matching SSL Meter)
        if (coilPos_ >= peakNeedleLinear_) {
            peakNeedleLinear_ = coilPos_;
            peakHoldSamples_ = peakHoldDurationSamples_;
        } else if (peakHoldMode_ == PeakHoldMode::Auto2s) {
            if (peakHoldSamples_ > 0) {
                --peakHoldSamples_;
            } else {
                peakNeedleLinear_ *= peakReleaseMult_;
                if (peakNeedleLinear_ < coilPos_) {
                    peakNeedleLinear_ = coilPos_;
                }
            }
        }

        // 4. Max numeric VU latch (SSL-style max readout in VU dB)
        const double curDb = linearToVuDb(coilPos_);
        if (coilPos_ > 1e-4 && (!hasMax_ || curDb > maxVuDb_)) {
            maxVuDb_ = curDb;
            hasMax_ = true;
        }

        // 5. Recessed Peak / Overload LED (lights on VU pegging >= +3.0 VU or actual digital clip >= 0.0 dBFS)
        const bool isDigitalClip = nonFinite || (absSample >= 0.9999); // True 0.0 dBFS digital clip (does not false-trigger on -0.1 dBFS mastered ceilings)
        const bool isVuOverload = (coilPos_ >= kPlus3VuLinear * 0.995);
        if (isDigitalClip) {
            digitalClipped_ = true;
        }
        if (isDigitalClip || isVuOverload) {
            overloadLed_ = 1.0;
            overloadHoldSamples_ = ledHoldDurationSamples_;
        } else if (overloadHoldSamples_ > 0) {
            --overloadHoldSamples_;
        } else {
            overloadLed_ *= ledDecayMult_;
            if (overloadLed_ < 1e-4) {
                overloadLed_ = 0.0;
            }
        }
    }

    // Current moving-coil position in linear voltage units (0.0 = -inf, 1.0 = 0 VU, 1.4125 = +3 VU)
    [[nodiscard]] double needleLinear() const noexcept { return coilPos_; }

    // Secondary red peak-hold needle in linear voltage units
    [[nodiscard]] double peakNeedleLinear() const noexcept { return peakNeedleLinear_; }

    // Current VU reading in dB relative to 0 VU (clamped at kMinDisplayDb)
    [[nodiscard]] double currentVuDb() const noexcept { return linearToVuDb(coilPos_); }

    // Latched max VU reading in dB relative to 0 VU
    [[nodiscard]] double maxVuDb() const noexcept { return hasMax_ ? maxVuDb_ : kMinDisplayDb; }

    [[nodiscard]] bool hasMax() const noexcept { return hasMax_; }

    // Top-right recessed Peak LED brightness [0.0, 1.0]
    [[nodiscard]] double overloadLed() const noexcept { return overloadLed_; }

    [[nodiscard]] bool digitalClipped() const noexcept { return digitalClipped_; }

    // Convert linear rectified VU voltage [0..1.465] to normalized meter scale [0..1]
    // Matches ANSI C16.5 / SSL VU linear-voltage arc geometry where 100% = 0 VU sits at ~70.8% of arc
    [[nodiscard]] static double linearToNormalizedArc(double linearVal) noexcept {
        return std::clamp(linearVal / kPlus3VuLinear, 0.0, 1.035);
    }

    [[nodiscard]] static double vuDbToNormalizedArc(double vuDb) noexcept {
        const double lin = std::pow(10.0, vuDb / 20.0);
        return linearToNormalizedArc(lin);
    }

    [[nodiscard]] static double linearToVuDb(double linearVal) noexcept {
        if (linearVal <= 0.01) { // -40 dB floor
            return kMinDisplayDb;
        }
        return std::max(kMinDisplayDb, 20.0 * std::log10(linearVal));
    }

private:
    void updateModeConstants() noexcept {
        // ANSI C16.5 / IEC 60268-17:
        //   zeta = 0.8127 => exact 1.25% overshoot (spec: 1.0% - 1.5%)
        //   omega_n = 13.62 rad/s => exact 300.0 ms rise to 99% of 0 VU on 1 kHz sine burst
        double omegaN = 13.62;
        double zeta = 0.8127;

        if (mode_ == MeterMode::VUFast) {
            omegaN = 27.24; // 150 ms rise time
            zeta = 0.785;   // ~1.8% lively studio bounce
        }

        omegaSq_ = omegaN * omegaN;
        twoZetaOmega_ = 2.0 * zeta * omegaN;

        // PPM constants: 10 ms integration attack, 1.7 s per 20 dB decay (IEC Type IIa / BBC)
        ppmAttackCoeff_ = 1.0 - std::exp(-1.0 / (0.005 * sampleRate_));
        ppmReleaseMult_ = std::pow(10.0, -1.0 / (1.7 * sampleRate_)); // -20 dB / 1.7 s => 10^(-1 / (1.7*fs))
        constexpr double ppmOmega = 60.0;
        constexpr double ppmZeta = 0.96;
        ppmCoilOmegaSq_ = ppmOmega * ppmOmega;
        ppmCoilTwoZetaOmega_ = 2.0 * ppmZeta * ppmOmega;

        // Peak needle hold (2.0 s) and smooth decay (~18 dB/s)
        peakHoldDurationSamples_ = static_cast<int>(sampleRate_ * 2.0);
        peakReleaseMult_ = std::pow(10.0, -18.0 / (20.0 * sampleRate_));

        // Incandescent LED hold (220 ms) and warm decay (120 ms tau)
        ledHoldDurationSamples_ = static_cast<int>(sampleRate_ * 0.22);
        ledDecayMult_ = std::exp(-1.0 / (0.12 * sampleRate_));
    }

    double sampleRate_ = 48000.0;
    double dt_ = 1.0 / 48000.0;

    double refDbFS_ = -18.0;
    double refRmsLinear_ = 0.12589254117941673; // 10^(-18/20)
    double invRefGain_ = kSineFormFactor / 0.12589254117941673;
    double invPeakRefGain_ = 1.0 / (0.12589254117941673 * 1.4142135623730951);

    MeterMode mode_ = MeterMode::VU;
    PeakHoldMode peakHoldMode_ = PeakHoldMode::Auto2s;

    double omegaSq_ = 169.5204;
    double twoZetaOmega_ = 21.1627;

    double ppmAttackCoeff_ = 0.004;
    double ppmReleaseMult_ = 0.99997;
    double ppmCoilOmegaSq_ = 3600.0;
    double ppmCoilTwoZetaOmega_ = 115.2;

    double coilPos_ = 0.0;
    double coilVel_ = 0.0;
    double ppmEnvelope_ = 0.0;

    double peakNeedleLinear_ = 0.0;
    int peakHoldSamples_ = 0;
    int peakHoldDurationSamples_ = 96000;
    double peakReleaseMult_ = 0.99995;

    double maxVuDb_ = kMinDisplayDb;
    bool hasMax_ = false;

    double overloadLed_ = 0.0;
    int overloadHoldSamples_ = 0;
    int ledHoldDurationSamples_ = 10560;
    double ledDecayMult_ = 0.9998;
    bool digitalClipped_ = false;
};

} // namespace dl_analogue
