#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace dl_analogue {

/**
 * Dependency-free validation helpers for untrusted input that reaches the plugin
 * from the host: saved project / preset state blobs and raw parameter values.
 * Kept JUCE-free so they can be unit-tested directly.
 */
namespace state_safety {

// A legitimate DL Analogue state blob is ~600 bytes with ~10 XML elements.
constexpr int kMaxStateBytes = 16 * 1024;
constexpr int kMaxXmlTags = 64;

/**
 * Rejects oversized or pathologically nested state before it reaches JUCE's
 * recursive XML parser (a crafted project with deeply nested elements could
 * otherwise exhaust the host thread's stack while the session loads).
 * Counting '<' bytes bounds both element count and nesting depth.
 */
[[nodiscard]] inline bool isStateBlobAcceptable(const void* data, int sizeInBytes) noexcept {
    if (data == nullptr || sizeInBytes <= 0 || sizeInBytes > kMaxStateBytes) {
        return false;
    }
    const auto* bytes = static_cast<const unsigned char*>(data);
    int tags = 0;
    for (int i = 0; i < sizeInBytes; ++i) {
        if (bytes[i] == '<' && ++tags > kMaxXmlTags) {
            return false;
        }
    }
    return true;
}

/**
 * Converts a raw (denormalised) choice-parameter value to a safe index.
 * Non-finite values map to the fallback; everything else is rounded and clamped.
 * (static_cast<int>(NaN) is undefined behaviour, so this must run first.)
 */
[[nodiscard]] inline int choiceIndex(float rawValue, int numChoices, int fallback = 0) noexcept {
    const int maxIndex = std::max(0, numChoices - 1);
    if (!std::isfinite(rawValue)) {
        return std::clamp(fallback, 0, maxIndex);
    }
    const float clamped = std::clamp(rawValue, 0.0f, static_cast<float>(maxIndex));
    return static_cast<int>(std::lround(clamped));
}

} // namespace state_safety
} // namespace dl_analogue
