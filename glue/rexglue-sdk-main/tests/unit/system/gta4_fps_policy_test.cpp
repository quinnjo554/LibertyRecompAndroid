#include <catch2/catch_test_macros.hpp>

#include "../../../gta4-recomp/src/gta4_fps_policy.h"

using gta4::fps::Band;
using gta4::fps::Classify;

TEST_CASE("FPS counter is green at the 30 FPS target", "[gta4][fps]") {
  CHECK(Classify(30.0) == Band::kOnTarget);
  CHECK(Classify(29.6) == Band::kOnTarget);  // A late frame in the window.
  CHECK(Classify(60.0) == Band::kOnTarget);
}

TEST_CASE("FPS counter is amber within 20% of the target", "[gta4][fps]") {
  CHECK(Classify(29.4) == Band::kNear);
  CHECK(Classify(24.0) == Band::kNear);
}

TEST_CASE("FPS counter is red below 24 FPS", "[gta4][fps]") {
  CHECK(Classify(23.9) == Band::kLow);
  CHECK(Classify(0.3) == Band::kLow);  // A loading-screen stall.
}
