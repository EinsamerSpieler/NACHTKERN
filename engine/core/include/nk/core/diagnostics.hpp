// SPDX-License-Identifier: MPL-2.0
#pragma once
#include <string>
#include <string_view>
namespace nk::core {
[[nodiscard]] std::string json_string(std::string_view input);
[[nodiscard]] std::string doctor_json();
}
