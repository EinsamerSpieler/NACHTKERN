// SPDX-License-Identifier: MPL-2.0
#include <nk/core/fixed_step.hpp>
#include <nk/core/diagnostics.hpp>
#include <cmath>
#include <iostream>
#include <limits>
namespace {
int failures = 0;
void check(bool value, const char* label) {
    if (!value) { std::cerr << "FAIL: " << label << '\n'; ++failures; }
}
}
int main() {
    using nk::core::FixedStep;
    FixedStep clock;
    const auto zero = clock.advance(0.0);
    check(zero && zero->ticks == 0 && zero->interpolation == 0.0, "zero elapsed");
    const auto half = clock.advance(FixedStep::step_seconds / 2.0);
    check(half && half->ticks == 0 && std::abs(half->interpolation - 0.5) < 1e-9, "half tick");
    check(clock.advance(FixedStep::step_seconds / 2.0).value_or(nk::core::StepResult{}).ticks == 1, "accumulated tick");
    clock.reset();
    const auto bounded = clock.advance(10.0);
    check(bounded && bounded->ticks == FixedStep::max_ticks && bounded->dropped_seconds > 9.0, "bounded catchup");
    clock.reset();
    (void)clock.advance(FixedStep::step_seconds / 2.0);
    for (const double invalid : {-1.0, std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN()}) {
        check(!clock.advance(invalid).has_value(), "invalid elapsed rejected");
    }
    check(clock.advance(FixedStep::step_seconds / 2.0).value_or(nk::core::StepResult{}).ticks == 1, "invalid elapsed preserves state");
    clock.reset();
    unsigned ticks = 0;
    for (int i = 0; i < 1440; ++i) ticks += clock.advance(1.0 / 144.0).value_or(nk::core::StepResult{}).ticks;
    check(ticks == 600, "ten seconds at 144 fps");
    check(nk::core::json_string("a\"\\\n") == "\"a\\\"\\\\\\u000a\"", "JSON escapes");
    check(nk::core::json_string("") == "\"\"", "empty JSON string");
    return failures == 0 ? 0 : 1;
}
