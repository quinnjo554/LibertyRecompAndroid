#include <rex/perf/frame_rate.h>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/logging.h>

#include <chrono>
#include <ctime>

REXCVAR_DEFINE_BOOL(perf_frame_log, false, "Perf",
                    "Append FPS, average and worst frame time for every second to "
                    "perf/frames-<time>.csv in the user folder");

namespace rex::perf {

FrameRateRecorder::~FrameRateRecorder() {
  CloseLog();
}

void FrameRateRecorder::RecordAt(double now_ms) {
  std::lock_guard lock(mutex_);
  const auto window = meter_.AddFrame(now_ms);
  if (!window) return;
  latest_ = *window;
  LogWindow(*window, now_ms);
}

FrameRateWindow FrameRateRecorder::Latest() const {
  std::lock_guard lock(mutex_);
  return latest_;
}

void FrameRateRecorder::SetLogDirectory(std::filesystem::path directory) {
  std::lock_guard lock(mutex_);
  CloseLog();
  log_directory_ = std::move(directory);
}

void FrameRateRecorder::CloseLog() {
  if (log_) std::fclose(log_);
  log_ = nullptr;
}

void FrameRateRecorder::OpenLog(double now_ms) {
  const std::filesystem::path directory = log_directory_ / "perf";
  std::error_code error;
  std::filesystem::create_directories(directory, error);
  char name[64];
  const std::time_t now = std::time(nullptr);
  std::strftime(name, sizeof(name), "frames-%Y%m%d-%H%M%S.csv", std::localtime(&now));
  log_ = rex::filesystem::OpenFile(directory / name, "w");
  if (!log_) {
    REXLOG_WARN("perf: cannot write frame log {}", (directory / name).string());
    return;
  }
  std::fputs("time_s,fps,average_ms,worst_ms,frames\n", log_);
  log_start_ms_ = now_ms;
  REXLOG_INFO("perf: frame log {}", (directory / name).string());
}

void FrameRateRecorder::LogWindow(const FrameRateWindow& window, double now_ms) {
  if (!REXCVAR_GET(perf_frame_log) || log_directory_.empty()) {
    CloseLog();
    return;
  }
  if (!log_) OpenLog(now_ms);
  if (!log_) return;
  std::fprintf(log_, "%.1f,%.1f,%.2f,%.2f,%u\n", (now_ms - log_start_ms_) / 1000.0, window.fps,
               window.average_ms, window.worst_ms, window.frames);
  std::fflush(log_);
}

namespace {

FrameRateRecorder& Recorder() {
  static FrameRateRecorder recorder;
  return recorder;
}

}  // namespace

void RecordPresentedFrame() {
  Recorder().RecordAt(std::chrono::duration<double, std::milli>(
                          std::chrono::steady_clock::now().time_since_epoch())
                          .count());
}

FrameRateWindow LatestFrameRate() {
  return Recorder().Latest();
}

void SetFrameRateLogDirectory(std::filesystem::path directory) {
  Recorder().SetLogDirectory(std::move(directory));
}

}  // namespace rex::perf
