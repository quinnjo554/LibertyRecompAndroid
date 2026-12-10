#pragma once

namespace gta4::fps {

// FPS counter colour against the game's 30 FPS target.
enum class Band { kOnTarget, kNear, kLow };

inline Band Classify(double fps) {
  if (fps >= 29.5) return Band::kOnTarget;
  if (fps >= 24.0) return Band::kNear;
  return Band::kLow;
}

}  // namespace gta4::fps
