#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <optional>
#include <thread>

#include "graphics/gta4_native/temporal/command_capture.h"

namespace temporal = rex::graphics::gta4_native::temporal;
using rex::graphics::gta4_native::TemporalCommand;
using rex::graphics::gta4_native::TemporalEvent;

namespace {
TemporalCommand Event(TemporalEvent event, uint32_t device, uint64_t instance = 0) {
  TemporalCommand command;
  command.event = event;
  command.device = device;
  command.instance = instance;
  return command;
}
}  // namespace

TEST_CASE("temporal capture attaches the pending instance to its own device's draws",
          "[gta4-native][temporal]") {
  temporal::CommandCapture capture;
  capture.Observe(Event(TemporalEvent::kInstance, 7, 42));
  const auto captured = capture.Capture(7);
  REQUIRE(captured);
  REQUIRE(captured->instance == 42);
  REQUIRE(capture.Capture(7) == captured);
  REQUIRE_FALSE(capture.Capture(8));

  capture.Observe(Event(TemporalEvent::kBeginScene, 7));
  REQUIRE_FALSE(capture.Capture(7));
  REQUIRE(captured->instance == 42);

  capture.Observe(Event(TemporalEvent::kInstance, 7, 43));
  capture.Observe(Event(TemporalEvent::kEndFrame, 7));
  REQUIRE_FALSE(capture.Capture(7));
  capture.Observe(Event(TemporalEvent::kInstance, 7, 44));
  capture.Reset();
  REQUIRE_FALSE(capture.Capture(7));
}

TEST_CASE("temporal capture never shares an instance across captures or threads",
          "[gta4-native][temporal]") {
  temporal::CommandCapture first;
  first.Observe(Event(TemporalEvent::kInstance, 1, 10));

  {
    temporal::CommandCapture other;
    REQUIRE_FALSE(other.Capture(1));
    other.Reset();
  }
  REQUIRE(first.Capture(1));
  REQUIRE(first.Capture(1)->instance == 10);

  bool seen_on_other_thread = true;
  std::thread([&] { seen_on_other_thread = bool(first.Capture(1)); }).join();
  REQUIRE_FALSE(seen_on_other_thread);

  // A destroyed capture's pending instance must not reach its successor,
  // even when the successor reuses the same storage.
  std::optional<temporal::CommandCapture> stale(std::in_place);
  stale->Observe(Event(TemporalEvent::kInstance, 2, 20));
  REQUIRE(stale->Capture(2));
  stale.reset();
  stale.emplace();
  REQUIRE_FALSE(stale->Capture(2));
  stale->Observe(Event(TemporalEvent::kInstance, 2, 21));
  REQUIRE(stale->Capture(2)->instance == 21);
}
