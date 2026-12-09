#pragma once
#include <string>

#include "DaySession.h"
#include "activities/Activity.h"

// Start of Day: pick the top three work and life todos, then block out the
// day. Opens on the morning flow (Work picks, Life picks, Blocking), or on the
// summary once today has blocks. Talks to the day API (see day/DayClient.h).
// This activity owns the session and runs the flow; each stage is a child
// screen that returns to it.
class DayActivity final : public Activity {
 public:
  explicit DayActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Day", renderer, mappedInput) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  bool skipLoopDelay() override { return true; }
  void render(RenderLock&&) override;

 private:
  enum class State { NeedsConfig, Loading, Saving, Error, Idle };
  enum class Step { None, Work, Life, Block, Summary, Retry };
  enum class Save { None, Picks, Blocks };

  void launchWifi();
  void onWifiSelectionComplete(bool connected);
  void load();
  bool showCached();       // the fallback when the server can't be reached
  bool showFreshCache();   // today's planned day, without going online at all
  void persist();
  void fail(day::Status status);
  void enter(Step step);

  day::Session session;
  State state = State::Loading;
  Step pending = Step::None;  // set by a child's result, run from loop()
  Save saving = Save::None;
  std::string message;
  bool shouldTearDownWifiOnExit = false;
  bool fromCache = false;       // showing the cached day, so Redo/Edit/Refresh must go online first
  bool cacheIsFallback = false;  // the cache is standing in for a server we could not reach
  Step retryStep = Step::None;  // what Redo or Edit asked for while offline
};
