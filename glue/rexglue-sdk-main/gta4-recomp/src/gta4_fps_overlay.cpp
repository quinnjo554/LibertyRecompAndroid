#include "gta4_fps_overlay.h"

#include "gta4_fps_policy.h"

#include <imgui.h>

#include <rex/cvar.h>
#include <rex/perf/frame_rate.h>

REXCVAR_DEFINE_BOOL(gta4_show_fps, false, "GTA IV/Performance",
                    "Show the presented frame rate and frame times in the top-left corner");

namespace gta4 {

// The readout changes once a second and every guest frame already repaints the
// UI. A continuous repaint redraws the whole screen at the panel rate and cost
// ~6 ms of GPU per game frame on the RP5.
bool FpsOverlay::WantsContinuousRepaint() const {
  return false;
}

void FpsOverlay::OnDraw(ImGuiIO& io) {
  (void)io;
  if (!REXCVAR_GET(gta4_show_fps)) return;
  const rex::perf::FrameRateWindow window = rex::perf::LatestFrameRate();
  if (!window.frames) return;
  const fps::Band band = fps::Classify(window.fps);
  const ImVec4 color = band == fps::Band::kOnTarget ? ImVec4(0.45f, 0.9f, 0.45f, 1.0f)
                       : band == fps::Band::kNear   ? ImVec4(1.0f, 0.8f, 0.3f, 1.0f)
                                                    : ImVec4(1.0f, 0.4f, 0.4f, 1.0f);
  ImGui::SetNextWindowPos(ImVec2(16, 16), ImGuiCond_Always);
  ImGui::SetNextWindowBgAlpha(0.5f);
  constexpr ImGuiWindowFlags kFlags =
      ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
      ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing |
      ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus;
  if (ImGui::Begin("##gta4_fps", nullptr, kFlags)) {
    ImGui::TextColored(color, "%.0f FPS", window.fps);
    ImGui::Text("%.1f ms  worst %.1f ms", window.average_ms, window.worst_ms);
  }
  ImGui::End();
}

}  // namespace gta4
