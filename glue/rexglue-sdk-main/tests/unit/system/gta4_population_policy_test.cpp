#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

#include <catch2/catch_test_macros.hpp>

#include <rex/cvar.h>

#include "../../../gta4-recomp/src/gta4_population_policy.h"

namespace population = gta4::population;

TEST_CASE("GTA IV population policy scales positive game requests",
          "[gta4][population]") {
  CHECK(std::bit_cast<uint32_t>(population::ScaleMultiplier(1.0f, 1.25)) ==
        0x3FA00000);
  CHECK(std::bit_cast<uint32_t>(population::ScaleMultiplier(0.5f, 1.25)) ==
        0x3F200000);
  CHECK(std::bit_cast<uint32_t>(population::ScaleMultiplier(2.0f, 1.25)) ==
        0x40200000);
}

TEST_CASE("GTA IV population policy preserves game suppression and sentinels",
          "[gta4][population]") {
  CHECK(std::bit_cast<uint32_t>(population::ScaleMultiplier(0.0f, 4.0)) ==
        0x00000000);
  CHECK(std::bit_cast<uint32_t>(population::ScaleMultiplier(-0.0f, 4.0)) ==
        0x80000000);
  CHECK(population::ScaleMultiplier(-1.0f, 4.0) == -1.0f);
  CHECK(std::isnan(population::ScaleMultiplier(
      std::numeric_limits<float>::quiet_NaN(), 4.0)));
  CHECK(population::ScaleMultiplier(
            -std::numeric_limits<float>::infinity(), 4.0) ==
        -std::numeric_limits<float>::infinity());
}

TEST_CASE("GTA IV population policy validates host scale and overflow",
          "[gta4][population]") {
  CHECK(population::ScaleMultiplier(1.0f, 0.0) == 0.0f);
  CHECK(population::ScaleMultiplier(1.0f, -1.0) == 1.0f);
  CHECK(population::ScaleMultiplier(
            1.0f, std::numeric_limits<double>::quiet_NaN()) == 1.0f);
  CHECK(population::ScaleMultiplier(
            std::numeric_limits<float>::max(), 4.0) ==
        std::numeric_limits<float>::max());
}

// The Advanced menu matches a choice by the cvar's printed value and rejects a
// change whose value does not read back the same.
REXCVAR_DEFINE_DOUBLE(test_population_density_scale, 1.0, "Test",
                      "Stand-in for gta4_*_density_scale");

TEST_CASE("GTA IV density menu choices read back unchanged from a double cvar",
          "[gta4][population]") {
  for (const std::string_view value : gta4::population::kDensityChoiceValues) {
    REQUIRE(rex::cvar::SetFlagByName("test_population_density_scale", value));
    CHECK(rex::cvar::GetFlagByName("test_population_density_scale") == value);
  }
}

TEST_CASE("GTA IV density default is one of the menu's choices", "[gta4][population]") {
  const std::string printed = std::to_string(gta4::population::kDefaultDensityScale);
  const auto& values = gta4::population::kDensityChoiceValues;
  CHECK(std::find(values.begin(), values.end(), printed) != values.end());
}

TEST_CASE("GTA IV density choices run from none to the original game level",
          "[gta4][population]") {
  const auto& values = gta4::population::kDensityChoiceValues;
  CHECK(values.front() == "0.000000");
  CHECK(values.back() == "1.000000");  // 1.0 is the original game's density.
  CHECK(std::is_sorted(values.begin(), values.end()));
}
