#pragma once

#include "AnalogMeterPhysics.h"
#include <atomic>
#include <cmath>

namespace dl_analogue {

struct ChannelSnapshot {
    float needleLinear = 0.0f;
    float peakNeedleLinear = 0.0f;
    float currentVuDb = -40.0f;
    float maxVuDb = -40.0f;
    float overloadLed = 0.0f;
    bool hasMax = false;
    bool digitalClipped = false;
};

struct StereoMeterSnapshot {
    ChannelSnapshot left;
    ChannelSnapshot right;
};

/**
 * Lock-free stereo meter engine bridging the real-time audio thread and the UI thread.
 * Audio thread writes relaxed atomics once per block; UI reads atomics at 60-144 Hz.
 * Zero mutexes, zero allocations, zero latency.
 */
class StereoMeterEngine {
public:
    void prepare(double sampleRate) noexcept {
        left_.prepare(sampleRate);
        right_.prepare(sampleRate);
        publishSnapshot();
    }

    void reset() noexcept {
        left_.reset();
        right_.reset();
        publishSnapshot();
    }

    void requestPeakReset() noexcept {
        peakResetRequested_.store(true, std::memory_order_release);
    }

    void setReferenceDbFS(double refDbFS) noexcept {
        refDbFS_.store(static_cast<float>(refDbFS), std::memory_order_relaxed);
    }

    void setMeterMode(MeterMode mode) noexcept {
        meterMode_.store(static_cast<int>(mode), std::memory_order_relaxed);
    }

    void setRouting(ChannelRouting routing) noexcept {
        routing_.store(static_cast<int>(routing), std::memory_order_relaxed);
    }

    void setPeakHoldMode(PeakHoldMode holdMode) noexcept {
        peakHoldMode_.store(static_cast<int>(holdMode), std::memory_order_relaxed);
    }

    // Process a stereo audio block without modifying the audio buffers (zero-latency pass-through).
    void processBlock(const float* leftIn, const float* rightIn, int numSamples) noexcept {
        if (numSamples <= 0 || leftIn == nullptr) {
            return;
        }

        // Sync UI parameter changes lock-free at block start
        const double refDb = static_cast<double>(refDbFS_.load(std::memory_order_relaxed));
        const auto mode = static_cast<MeterMode>(meterMode_.load(std::memory_order_relaxed));
        const auto routing = static_cast<ChannelRouting>(routing_.load(std::memory_order_relaxed));
        const auto peakHold = static_cast<PeakHoldMode>(peakHoldMode_.load(std::memory_order_relaxed));

        left_.setReferenceDbFS(refDb);
        right_.setReferenceDbFS(refDb);
        left_.setMode(mode);
        right_.setMode(mode);
        left_.setPeakHoldMode(peakHold);
        right_.setPeakHoldMode(peakHold);

        if (peakResetRequested_.exchange(false, std::memory_order_acq_rel)) {
            left_.resetPeaks();
            right_.resetPeaks();
        }

        const float* rPtr = (rightIn != nullptr) ? rightIn : leftIn;
        constexpr float kInvSqrt2 = 0.7071067811865475244f;

        if (routing == ChannelRouting::Stereo) {
            for (int i = 0; i < numSamples; ++i) {
                left_.processSample(leftIn[i]);
                right_.processSample(rPtr[i]);
            }
        } else if (routing == ChannelRouting::MidSide) {
            for (int i = 0; i < numSamples; ++i) {
                const float mid = (leftIn[i] + rPtr[i]) * kInvSqrt2;
                const float side = (leftIn[i] - rPtr[i]) * kInvSqrt2;
                left_.processSample(mid);
                right_.processSample(side);
            }
        } else { // MonoSum
            for (int i = 0; i < numSamples; ++i) {
                const float mono = (leftIn[i] + rPtr[i]) * 0.5f;
                left_.processSample(mono);
                right_.processSample(mono);
            }
        }

        publishSnapshot();
    }

    [[nodiscard]] StereoMeterSnapshot readSnapshot() const noexcept {
        StereoMeterSnapshot snap;
        snap.left.needleLinear = leftNeedle_.load(std::memory_order_relaxed);
        snap.left.peakNeedleLinear = leftPeak_.load(std::memory_order_relaxed);
        snap.left.currentVuDb = leftCurDb_.load(std::memory_order_relaxed);
        snap.left.maxVuDb = leftMaxDb_.load(std::memory_order_relaxed);
        snap.left.overloadLed = leftLed_.load(std::memory_order_relaxed);
        snap.left.hasMax = leftHasMax_.load(std::memory_order_relaxed);
        snap.left.digitalClipped = leftClipped_.load(std::memory_order_relaxed);

        snap.right.needleLinear = rightNeedle_.load(std::memory_order_relaxed);
        snap.right.peakNeedleLinear = rightPeak_.load(std::memory_order_relaxed);
        snap.right.currentVuDb = rightCurDb_.load(std::memory_order_relaxed);
        snap.right.maxVuDb = rightMaxDb_.load(std::memory_order_relaxed);
        snap.right.overloadLed = rightLed_.load(std::memory_order_relaxed);
        snap.right.hasMax = rightHasMax_.load(std::memory_order_relaxed);
        snap.right.digitalClipped = rightClipped_.load(std::memory_order_relaxed);
        return snap;
    }

private:
    void publishSnapshot() noexcept {
        leftNeedle_.store(static_cast<float>(left_.needleLinear()), std::memory_order_relaxed);
        leftPeak_.store(static_cast<float>(left_.peakNeedleLinear()), std::memory_order_relaxed);
        leftCurDb_.store(static_cast<float>(left_.currentVuDb()), std::memory_order_relaxed);
        leftMaxDb_.store(static_cast<float>(left_.maxVuDb()), std::memory_order_relaxed);
        leftLed_.store(static_cast<float>(left_.overloadLed()), std::memory_order_relaxed);
        leftHasMax_.store(left_.hasMax(), std::memory_order_relaxed);
        leftClipped_.store(left_.digitalClipped(), std::memory_order_relaxed);

        rightNeedle_.store(static_cast<float>(right_.needleLinear()), std::memory_order_relaxed);
        rightPeak_.store(static_cast<float>(right_.peakNeedleLinear()), std::memory_order_relaxed);
        rightCurDb_.store(static_cast<float>(right_.currentVuDb()), std::memory_order_relaxed);
        rightMaxDb_.store(static_cast<float>(right_.maxVuDb()), std::memory_order_relaxed);
        rightLed_.store(static_cast<float>(right_.overloadLed()), std::memory_order_relaxed);
        rightHasMax_.store(right_.hasMax(), std::memory_order_relaxed);
        rightClipped_.store(right_.digitalClipped(), std::memory_order_relaxed);
    }

    AnalogMeterChannel left_;
    AnalogMeterChannel right_;

    std::atomic<float> refDbFS_{-18.0f};
    std::atomic<int> meterMode_{static_cast<int>(MeterMode::VU)};
    std::atomic<int> routing_{static_cast<int>(ChannelRouting::Stereo)};
    std::atomic<int> peakHoldMode_{static_cast<int>(PeakHoldMode::Auto2s)};
    std::atomic<bool> peakResetRequested_{false};

    std::atomic<float> leftNeedle_{0.0f};
    std::atomic<float> leftPeak_{0.0f};
    std::atomic<float> leftCurDb_{-40.0f};
    std::atomic<float> leftMaxDb_{-40.0f};
    std::atomic<float> leftLed_{0.0f};
    std::atomic<bool> leftHasMax_{false};
    std::atomic<bool> leftClipped_{false};

    std::atomic<float> rightNeedle_{0.0f};
    std::atomic<float> rightPeak_{0.0f};
    std::atomic<float> rightCurDb_{-40.0f};
    std::atomic<float> rightMaxDb_{-40.0f};
    std::atomic<float> rightLed_{0.0f};
    std::atomic<bool> rightHasMax_{false};
    std::atomic<bool> rightClipped_{false};
};

} // namespace dl_analogue
