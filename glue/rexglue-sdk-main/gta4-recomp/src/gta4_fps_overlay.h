#pragma once

#include <rex/ui/imgui_dialog.h>

namespace gta4 {

// Corner readout of the presented frame rate (gta4_show_fps).
class FpsOverlay final : public rex::ui::ImGuiDialog {
 public:
  explicit FpsOverlay(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}
  bool WantsContinuousRepaint() const override;

 protected:
  void OnDraw(ImGuiIO& io) override;
};

}  // namespace gta4
