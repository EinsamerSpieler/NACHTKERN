// SPDX-License-Identifier: MPL-2.0
#pragma once
#include <cstdint>
#include <optional>

namespace nk::core {
struct StepResult {
    std::uint32_t ticks{};
    double interpolation{};
    double dropped_seconds{};
};
// A bounded simulation clock. Call advance once per frame on the owning thread.
// Invalid elapsed times are rejected without changing state.
class FixedStep final {
public:
    static constexpr double step_seconds = 1.0 / 60.0;
    static constexpr std::uint32_t max_ticks = 8;
    [[nodiscard]] std::optional<StepResult> advance(double elapsed_seconds) noexcept;
    void reset() noexcept { accumulator_ = 0.0; }
private:
    double accumulator_{};
};
}
