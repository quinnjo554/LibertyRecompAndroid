#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <rex/cvar.h>
#include <rex/perf/frame_rate.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using Catch::Approx;
using rex::perf::FrameRateMeter;

namespace {

// Feeds frames every interval_ms starting at start_ms; returns the first window.
std::optional<rex::perf::FrameRateWindow> Run(FrameRateMeter& meter, double start_ms,
                                              double interval_ms, int frames) {
  std::optional<rex::perf::FrameRateWindow> window;
  for (int i = 0; i <= frames && !window; ++i) window = meter.AddFrame(start_ms + i * interval_ms);
  return window;
}

}  // namespace

TEST_CASE("Frame rate meter reports a steady 30 FPS after one second", "[perf][frame_rate]") {
  FrameRateMeter meter;
  const auto window = Run(meter, 5000.0, 1000.0 / 30.0, 30);
  REQUIRE(window);
  CHECK(window->frames == 30);
  CHECK(window->fps == Approx(30.0));
  CHECK(window->average_ms == Approx(33.333).epsilon(0.001));
  CHECK(window->worst_ms == Approx(33.333).epsilon(0.001));
}

TEST_CASE("Frame rate meter waits a full second before reporting", "[perf][frame_rate]") {
  FrameRateMeter meter;
  CHECK_FALSE(Run(meter, 0.0, 1000.0 / 60.0, 59));
}

TEST_CASE("Frame rate meter keeps a hitch as the worst frame", "[perf][frame_rate]") {
  FrameRateMeter meter;
  meter.AddFrame(0.0);
  for (int i = 1; i <= 20; ++i) meter.AddFrame(i * 33.0);
  const auto window = meter.AddFrame(20 * 33.0 + 400.0);  // One 400 ms stall, 1060 ms in.
  REQUIRE(window);
  CHECK(window->frames == 21);
  CHECK(window->worst_ms == Approx(400.0));
  CHECK(window->fps == Approx(21 * 1000.0 / 1060.0));
}

TEST_CASE("Frame rate meter starts each window fresh", "[perf][frame_rate]") {
  FrameRateMeter meter;
  meter.AddFrame(0.0);
  meter.AddFrame(900.0);  // Slow first window.
  REQUIRE(meter.AddFrame(1000.0));
  const auto second = Run(meter, 1000.0 + 1000.0 / 60.0, 1000.0 / 60.0, 60);
  REQUIRE(second);
  CHECK(second->fps == Approx(60.0).epsilon(0.02));
  CHECK(second->worst_ms == Approx(1000.0 / 60.0));
}

namespace {

std::filesystem::path FreshDirectory(const char* name) {
  const auto directory = std::filesystem::temp_directory_path() / name;
  std::filesystem::remove_all(directory);
  std::filesystem::create_directories(directory);
  return directory;
}

std::vector<std::filesystem::path> FrameLogs(const std::filesystem::path& directory) {
  std::vector<std::filesystem::path> logs;
  if (!std::filesystem::is_directory(directory / "perf")) return logs;
  for (const auto& entry : std::filesystem::directory_iterator(directory / "perf"))
    logs.push_back(entry.path());
  return logs;
}

std::vector<std::string> Lines(const std::filesystem::path& file) {
  std::ifstream in(file);
  std::vector<std::string> lines;
  for (std::string line; std::getline(in, line);) lines.push_back(line);
  return lines;
}

void PresentSeconds(rex::perf::FrameRateRecorder& recorder, double start_ms, int seconds) {
  for (int frame = 0; frame <= seconds * 30; ++frame)
    recorder.RecordAt(start_ms + frame * 1000.0 / 30.0);
}

}  // namespace

TEST_CASE("Frame log writes one CSV line per second when enabled", "[perf][frame_rate]") {
  const auto directory = FreshDirectory("rex_frame_log_on");
  rex::perf::FrameRateRecorder recorder;
  recorder.SetLogDirectory(directory);
  REQUIRE(rex::cvar::SetFlagByName("perf_frame_log", "true"));
  PresentSeconds(recorder, 0.0, 2);
  CHECK(recorder.Latest().fps == Approx(30.0));
  REQUIRE(rex::cvar::SetFlagByName("perf_frame_log", "false"));
  recorder.RecordAt(5000.0);  // Closes the file.

  const auto logs = FrameLogs(directory);
  REQUIRE(logs.size() == 1);
  CHECK(logs[0].filename().string().starts_with("frames-"));
  const auto lines = Lines(logs[0]);
  REQUIRE(lines.size() == 3);
  CHECK(lines[0] == "time_s,fps,average_ms,worst_ms,frames");
  CHECK(lines[1] == "0.0,30.0,33.33,33.33,30");
  CHECK(lines[2] == "1.0,30.0,33.33,33.33,30");
}

TEST_CASE("Frame log writes nothing while disabled", "[perf][frame_rate]") {
  const auto directory = FreshDirectory("rex_frame_log_off");
  rex::perf::FrameRateRecorder recorder;
  recorder.SetLogDirectory(directory);
  REQUIRE(rex::cvar::SetFlagByName("perf_frame_log", "false"));
  PresentSeconds(recorder, 0.0, 2);
  CHECK(FrameLogs(directory).empty());
  CHECK(recorder.Latest().frames == 30);
}

TEST_CASE("Frame log needs a directory", "[perf][frame_rate]") {
  rex::perf::FrameRateRecorder recorder;
  REQUIRE(rex::cvar::SetFlagByName("perf_frame_log", "true"));
  PresentSeconds(recorder, 0.0, 2);
  REQUIRE(rex::cvar::SetFlagByName("perf_frame_log", "false"));
  CHECK(recorder.Latest().frames == 30);
}
