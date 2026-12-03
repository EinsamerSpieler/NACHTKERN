// SPDX-License-Identifier: MPL-2.0
#include <nk/core/fixed_step.hpp>
#include <algorithm>
#include <cmath>

namespace nk::core {
std::optional<StepResult> FixedStep::advance(double elapsed) noexcept {
    if (!std::isfinite(elapsed) || elapsed < 0.0) {
        return std::nullopt;
    }
    constexpr double max_elapsed = step_seconds * max_ticks;
    const double accepted = std::min(elapsed, max_elapsed);
    accumulator_ += accepted;
    const auto ticks = std::min(max_ticks, static_cast<std::uint32_t>(std::floor(accumulator_ / step_seconds + 1e-12)));
    accumulator_ = std::max(0.0, accumulator_ - static_cast<double>(ticks) * step_seconds);
    return StepResult{ticks, std::clamp(accumulator_ / step_seconds, 0.0, 1.0), elapsed - accepted};
}
}
