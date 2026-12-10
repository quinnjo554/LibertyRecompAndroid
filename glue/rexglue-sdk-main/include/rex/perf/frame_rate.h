#pragma once
// Presented frame rate, measured where the renderer finishes a present and
// read by the game's FPS counter. With perf_frame_log on, each one-second
// window is also appended to <log directory>/perf/frames-<time>.csv.

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <optional>

namespace rex::perf {

// One second of presented frames.
struct FrameRateWindow {
  double fps = 0;
  double average_ms = 0;
  double worst_ms = 0;
  uint32_t frames = 0;
};

// Folds present times (milliseconds on any monotonic clock) into windows of
// at least one second. A long gap (a loading screen, a hitch) stays inside
// the window it ends, so it lowers fps and shows up as worst_ms.
class FrameRateMeter {
 public:
  std::optional<FrameRateWindow> AddFrame(double now_ms) {
    if (start_ms_ < 0) {
      start_ms_ = last_ms_ = now_ms;
      return std::nullopt;
    }
    worst_ms_ = std::max(worst_ms_, now_ms - last_ms_);
    last_ms_ = now_ms;
    ++frames_;
    const double elapsed = now_ms - start_ms_;
    if (elapsed < 1000.0) return std::nullopt;
    const FrameRateWindow window{frames_ * 1000.0 / elapsed, elapsed / frames_, worst_ms_,
                                 frames_};
    start_ms_ = now_ms;
    worst_ms_ = 0;
    frames_ = 0;
    return window;
  }

 private:
  double start_ms_ = -1;
  double last_ms_ = -1;
  double worst_ms_ = 0;
  uint32_t frames_ = 0;
};

// A meter plus its CSV log (perf_frame_log). Thread-safe.
class FrameRateRecorder {
 public:
  ~FrameRateRecorder();
  void RecordAt(double now_ms);
  FrameRateWindow Latest() const;
  // Logging stays off until a directory is set.
  void SetLogDirectory(std::filesystem::path directory);

 private:
  void CloseLog();
  void OpenLog(double now_ms);
  void LogWindow(const FrameRateWindow& window, double now_ms);

  mutable std::mutex mutex_;
  FrameRateMeter meter_;
  FrameRateWindow latest_;
  std::filesystem::path log_directory_;
  FILE* log_ = nullptr;
  double log_start_ms_ = 0;
};

// The process-wide recorder. The renderer calls this once per presented frame.
void RecordPresentedFrame();
// The last completed window; frames == 0 before the first one.
FrameRateWindow LatestFrameRate();
// Where perf_frame_log writes; logging stays off until this is set.
void SetFrameRateLogDirectory(std::filesystem::path directory);

}  // namespace rex::perf
