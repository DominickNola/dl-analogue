#include "../source/dsp/StereoMeterEngine.h"
#include "../source/StateSafety.h"

#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

using namespace dl_analogue;

namespace {

constexpr double kTwoPi = 6.28318530717958647692;

void expectNear(double actual, double expected, double tolerance, const char* label) {
    if (std::abs(actual - expected) > tolerance) {
        std::cerr << "[FAIL] " << label << ": actual=" << actual
                  << ", expected=" << expected << " (+/- " << tolerance << ")\n";
        std::exit(1);
    }
    std::cout << "[PASS] " << label << ": " << actual << " (expected " << expected << ")\n";
}

// Verify ANSI C16.5 / IEC 60268-17 VU ballistics:
// - 1 kHz sine at -18.0 dBFS RMS settles to 0.0 VU (1.000)
// - Rise time to 99% of 0 VU is 300 ms (+/- 10 ms)
// - Overshoot is 1.0% - 1.5%
// - Fall time from 0 VU to 1% (-40 dB) is ~300 ms
void testAnsiVuBallistics(double sampleRate) {
    AnalogMeterChannel ch;
    ch.prepare(sampleRate);
    ch.setReferenceDbFS(-18.0);
    ch.setMode(MeterMode::VU);

    const double rms = std::pow(10.0, -18.0 / 20.0);
    const double amp = rms * std::sqrt(2.0);
    const int totalSamples = static_cast<int>(sampleRate * 1.5);

    double riseTimeSec = -1.0;
    double maxPos = 0.0;

    for (int i = 0; i < totalSamples; ++i) {
        const float s = static_cast<float>(amp * std::sin(kTwoPi * 1000.0 * static_cast<double>(i) / sampleRate));
        ch.processSample(s);
        const double pos = ch.needleLinear();
        if (riseTimeSec < 0.0 && pos >= 0.99) {
            riseTimeSec = static_cast<double>(i) / sampleRate;
        }
        if (pos > maxPos) {
            maxPos = pos;
        }
    }

    const double settledPos = ch.needleLinear();
    const double settledVuDb = ch.currentVuDb();
    const double overshootPct = (maxPos - 1.0) * 100.0;

    expectNear(riseTimeSec * 1000.0, 300.0, 12.0, "VU 99% rise time (ms)");
    expectNear(overshootPct, 1.25, 0.30, "VU overshoot (%)");
    expectNear(settledPos, 1.0, 0.006, "VU steady-state linear at 0 VU");
    expectNear(settledVuDb, 0.0, 0.06, "VU steady-state dB at -18 dBFS");

    // Test fall time back down to <= 0.01 (1%)
    double fallTimeSec = -1.0;
    for (int i = 0; i < static_cast<int>(sampleRate * 1.0); ++i) {
        ch.processSample(0.0f);
        if (fallTimeSec < 0.0 && ch.needleLinear() <= 0.01) {
            fallTimeSec = static_cast<double>(i) / sampleRate;
        }
    }
    expectNear(fallTimeSec * 1000.0, 300.0, 18.0, "VU fall time to 1% (ms)");
}

void testSampleRateInvariance() {
    const double rates[] = {44100.0, 48000.0, 96000.0, 192000.0};
    double baselinePosAt200ms = -1.0;

    for (double sr : rates) {
        AnalogMeterChannel ch;
        ch.prepare(sr);
        ch.setReferenceDbFS(-18.0);
        const double amp = std::pow(10.0, -18.0 / 20.0) * std::sqrt(2.0);
        const int n = static_cast<int>(sr * 0.200);
        for (int i = 0; i < n; ++i) {
            ch.processSample(static_cast<float>(amp * std::sin(kTwoPi * 1000.0 * static_cast<double>(i) / sr)));
        }
        if (baselinePosAt200ms < 0.0) {
            baselinePosAt200ms = ch.needleLinear();
        } else {
            expectNear(ch.needleLinear(), baselinePosAt200ms, 0.004, "Sample-rate invariance @ 200ms");
        }
    }
}

void testEndStopsAndOverloadLed() {
    AnalogMeterChannel ch;
    ch.prepare(48000.0);
    ch.setReferenceDbFS(-18.0);

    // Slam with full-scale 0 dBFS sine (+18 VU above reference)
    for (int i = 0; i < 48000; ++i) {
        ch.processSample(static_cast<float>(1.0 * std::sin(kTwoPi * 1000.0 * static_cast<double>(i) / 48000.0)));
    }
    if (ch.needleLinear() > AnalogMeterChannel::kMaxStopLinear + 1e-6) {
        std::cerr << "[FAIL] Needle exceeded mechanical end-stop\n";
        std::exit(1);
    }
    if (ch.overloadLed() < 0.99 || !ch.digitalClipped()) {
        std::cerr << "[FAIL] Overload LED or clip flag failed to trigger on hot signal\n";
        std::exit(1);
    }
    std::cout << "[PASS] Mechanical end-stop & Peak LED clip trigger\n";
}

void testQuietTrackWithTransientsDoesNotFalseClip() {
    AnalogMeterChannel ch;
    ch.prepare(48000.0);
    ch.setReferenceDbFS(-18.0);

    // Quiet -24 dBFS sine bed with sharp -6 dBFS (0.50) 2ms drum transients every 250ms
    const double bedAmp = std::pow(10.0, -24.0 / 20.0) * std::sqrt(2.0);
    for (int i = 0; i < 48000; ++i) {
        double s = bedAmp * std::sin(kTwoPi * 440.0 * static_cast<double>(i) / 48000.0);
        if ((i % 12000) < 96) { // 2ms sharp transient at -6 dBFS
            s = 0.50 * std::sin(kTwoPi * 1800.0 * static_cast<double>(i) / 48000.0);
        }
        ch.processSample(static_cast<float>(s));
    }
    if (ch.peakNeedleLinear() > 0.85) {
        std::cerr << "[FAIL] Red peak needle falsely pegged on quiet track transients: "
                  << ch.peakNeedleLinear() << "\n";
        std::exit(1);
    }
    if (ch.overloadLed() > 0.01 || ch.digitalClipped()) {
        std::cerr << "[FAIL] Overload LED falsely triggered on quiet track transients\n";
        std::exit(1);
    }
    std::cout << "[PASS] Quiet track with sharp -6 dBFS transients does not false-clip red needle or LED\n";
}

void testStereoMidSideAndReset() {
    StereoMeterEngine engine;
    engine.prepare(48000.0);
    engine.setReferenceDbFS(-18.0);
    engine.setRouting(ChannelRouting::MidSide);

    const int n = 48000;
    std::vector<float> left(n), right(n);
    const double amp = std::pow(10.0, -18.0 / 20.0) * std::sqrt(2.0);
    for (int i = 0; i < n; ++i) {
        const float s = static_cast<float>(amp * std::sin(kTwoPi * 1000.0 * static_cast<double>(i) / 48000.0));
        left[i] = s;
        right[i] = s; // Pure mono -> Mid = +3 dB (sqrt(2)), Side = 0
    }

    engine.processBlock(left.data(), right.data(), n);
    auto snap = engine.readSnapshot();
    expectNear(snap.left.currentVuDb, 3.01, 0.15, "Mid/Side mono signal -> Mid at +3 VU");
    expectNear(snap.right.needleLinear, 0.0, 0.001, "Mid/Side mono signal -> Side at 0");

    // Reset peaks and feed silence
    engine.requestPeakReset();
    std::vector<float> silence(48000, 0.0f);
    engine.processBlock(silence.data(), silence.data(), 48000);
    snap = engine.readSnapshot();
    if (snap.left.overloadLed > 0.05f) {
        std::cerr << "[FAIL] Overload LED did not decay after reset\n";
        std::exit(1);
    }
    std::cout << "[PASS] StereoMeterEngine M/S routing and peak reset\n";
}

void expectTrue(bool cond, const char* label) {
    if (!cond) {
        std::cerr << "[FAIL] " << label << "\n";
        std::exit(1);
    }
    std::cout << "[PASS] " << label << "\n";
}

// A NaN / Inf sample from an upstream plug-in must not freeze the needles.
void testNonFiniteInputDoesNotPoisonState() {
    for (auto mode : { MeterMode::VU, MeterMode::VUFast, MeterMode::PPM }) {
        AnalogMeterChannel ch;
        ch.prepare(48000.0);
        ch.setMode(mode);
        ch.setReferenceDbFS(-18.0);

        const double amp = std::pow(10.0, -18.0 / 20.0) * std::sqrt(2.0);
        auto feedSine = [&](int n) {
            for (int i = 0; i < n; ++i) {
                ch.processSample(static_cast<float>(amp * std::sin(kTwoPi * 1000.0 * i / 48000.0)));
            }
        };

        feedSine(24000);
        ch.processSample(std::numeric_limits<float>::quiet_NaN());
        ch.processSample(std::numeric_limits<float>::infinity());
        ch.processSample(-std::numeric_limits<float>::infinity());
        expectTrue(std::isfinite(ch.needleLinear()) && std::isfinite(ch.peakNeedleLinear()),
                   "Needle stays finite after NaN/Inf samples");
        expectTrue(ch.overloadLed() > 0.99, "Non-finite samples light the overload LED");

        feedSine(48000); // Needle must keep tracking real audio afterwards
        expectTrue(std::isfinite(ch.currentVuDb()) && ch.needleLinear() > 0.5,
                   "Needle recovers and tracks audio after NaN/Inf");
    }

    // NaN reference level must fall back to a sane value
    AnalogMeterChannel ch;
    ch.prepare(48000.0);
    ch.setReferenceDbFS(std::numeric_limits<double>::quiet_NaN());
    ch.processSample(0.1f);
    expectTrue(std::isfinite(ch.needleLinear()), "NaN reference level is rejected");

    // Engine-level: float overflow in Mid/Side sum (FLT_MAX + FLT_MAX = Inf)
    StereoMeterEngine engine;
    engine.prepare(48000.0);
    engine.setRouting(ChannelRouting::MidSide);
    std::vector<float> big(512, std::numeric_limits<float>::max());
    engine.processBlock(big.data(), big.data(), 512);
    const auto snap = engine.readSnapshot();
    expectTrue(std::isfinite(snap.left.needleLinear) && std::isfinite(snap.right.needleLinear),
               "Mid/Side float overflow does not poison engine");
}

// Host-supplied state blobs and parameter values are untrusted.
void testStateSafety() {
    using namespace state_safety;

    const std::string good = "<?xml version=\"1.0\"?><DLAnalogueState editorWidth=\"780\">"
                             "<PARAM id=\"meter_mode\" value=\"0\"/><PARAM id=\"routing\" value=\"0\"/>"
                             "</DLAnalogueState>";
    expectTrue(isStateBlobAcceptable(good.data(), static_cast<int>(good.size())), "Normal state blob accepted");

    std::string nested;
    for (int i = 0; i < 5000; ++i) nested += "<a>";
    expectTrue(!isStateBlobAcceptable(nested.data(), static_cast<int>(nested.size())),
               "Deeply nested XML state rejected before parsing");

    std::string huge(kMaxStateBytes + 1, ' ');
    expectTrue(!isStateBlobAcceptable(huge.data(), static_cast<int>(huge.size())), "Oversized state rejected");
    expectTrue(!isStateBlobAcceptable(nullptr, 10), "Null state rejected");
    expectTrue(!isStateBlobAcceptable(good.data(), 0), "Empty state rejected");
    expectTrue(!isStateBlobAcceptable(good.data(), -5), "Negative size rejected");

    expectTrue(choiceIndex(std::numeric_limits<float>::quiet_NaN(), 3) == 0, "NaN choice -> fallback");
    expectTrue(choiceIndex(std::numeric_limits<float>::quiet_NaN(), 9, 1) == 1, "NaN ref -> default -18 dBFS");
    expectTrue(choiceIndex(std::numeric_limits<float>::infinity(), 3) == 0, "Inf choice -> fallback");
    expectTrue(choiceIndex(-7.0f, 3) == 0, "Negative choice clamped");
    expectTrue(choiceIndex(99.0f, 3) == 2, "Large choice clamped");
    expectTrue(choiceIndex(1.6f, 3) == 2, "Choice rounded");
}

} // namespace


int main() {
    std::cout << "=== DL Analogue DSP Physics Unit Tests ===\n";
    testAnsiVuBallistics(48000.0);
    testSampleRateInvariance();
    testEndStopsAndOverloadLed();
    testQuietTrackWithTransientsDoesNotFalseClip();
    testStereoMidSideAndReset();
    testNonFiniteInputDoesNotPoisonState();
    testStateSafety();
    std::cout << "All DSP tests passed!\n";
    return 0;
}
