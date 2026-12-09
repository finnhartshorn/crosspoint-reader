#include "DayActivity.h"

#include <GfxRenderer.h>
#include <HalClock.h>
#include <Logging.h>
#include <WiFi.h>

#include "CrossPointSettings.h"
#include "DayCalendarActivity.h"
#include "DayPickActivity.h"
#include "DayTaskListActivity.h"
#include "MappedInputManager.h"
#include "SilentRestart.h"
#include "activities/network/WifiSelectionActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace {

// Whether a cached day is from before today, by the device's clock. Without a
// clock that has been set there is no telling, so it counts as usable (its date
// is in the title). The clock runs in the device's timezone setting.
bool isFromBefore(const std::string& date) {
  struct tm now;
  if (!SETTINGS.clockHasBeenSynced || !halClock.localTime(now)) return false;
  char today[16];
  snprintf(today, sizeof(today), "%04d-%02d-%02d", now.tm_year + 1900, now.tm_mon + 1, now.tm_mday);
  return date != today;
}

// Whether a cached day is certainly today's: the clock has been set and agrees.
bool isToday(const std::string& date) {
  struct tm now;
  if (!SETTINGS.clockHasBeenSynced || !halClock.localTime(now)) return false;
  char today[16];
  snprintf(today, sizeof(today), "%04d-%02d-%02d", now.tm_year + 1900, now.tm_mon + 1, now.tm_mday);
  return date == today;
}

}  // namespace

void DayActivity::onEnter() {
  Activity::onEnter();
  pending = Step::None;
  if (!session.client.loadConfig()) {
    state = State::NeedsConfig;
    requestUpdate();
    return;
  }
  // Today's planned day is already on the card: show it and stay offline.
  if (showFreshCache()) return;
  state = State::Loading;
  if (WiFi.status() == WL_CONNECTED) {
    requestUpdate();
    return;
  }
  shouldTearDownWifiOnExit = true;
  launchWifi();
}

void DayActivity::onExit() {
  Activity::onExit();
  // A Wi-Fi session fragments the heap; reboot to Home on a clean one, as the other Wi-Fi screens do.
  if (shouldTearDownWifiOnExit && WiFi.getMode() != WIFI_MODE_NULL) {
    WiFi.disconnect(false);
    delay(30);
    silentRestart();
  }
}

void DayActivity::launchWifi() {
  startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput),
                         [this](const ActivityResult& result) { onWifiSelectionComplete(!result.isCancelled); });
}

void DayActivity::onWifiSelectionComplete(const bool connected) {
  if (!connected) {
    // No Wi-Fi: show the last day we have, or leave if there isn't one.
    if (!showCached()) finish();
    return;
  }
  state = State::Loading;
  requestUpdate();
}

void DayActivity::fail(const day::Status status) {
  switch (status) {
    case day::Status::NotConfigured:
      message = "No day server set";
      break;
    case day::Status::Network:
      message = "Can't reach the day server";
      break;
    case day::Status::Unauthorized:
      message = "The day server refused the token";
      break;
    case day::Status::BadReply:
      message = "Unexpected reply from the server";
      break;
    default:
      message = session.client.lastError().empty() ? "The server refused that" : session.client.lastError();
  }
  state = State::Error;
  requestUpdate();
}

// Today's day from the cache, when it is certainly today's and already planned (so
// there is nothing the server is needed for). The summary opens without Wi-Fi;
// Redo, Edit and Refresh go online.
bool DayActivity::showFreshCache() {
  day::Day cached;
  if (!session.client.loadCache(cached) || !isToday(cached.date) || cached.blocks.empty()) return false;
  session.data = std::move(cached);
  session.begin();
  fromCache = true;
  cacheIsFallback = false;
  retryStep = Step::None;
  state = State::Idle;
  pending = Step::Summary;
  requestUpdate();
  return true;
}

// The last day that was fetched or saved, if it is today's, as a read-only summary. Redo and Edit
// from it try the network again.
bool DayActivity::showCached() {
  day::Day cached;
  if (!session.client.loadCache(cached)) return false;
  // Yesterday's plan is no use today.
  if (isFromBefore(cached.date)) return false;
  session.data = std::move(cached);
  session.begin();
  fromCache = true;
  cacheIsFallback = true;
  retryStep = Step::None;
  state = State::Idle;
  pending = Step::Summary;
  return true;
}

void DayActivity::load() {
  const day::Status status = session.client.fetch(session.data);
  // The server can't be reached: fall back to the cache. Anything else (a
  // refused token, a bad reply) is a problem to show.
  if (status == day::Status::Network && showCached()) return;
  if (status != day::Status::Ok) return fail(status);
  fromCache = false;
  cacheIsFallback = false;
  session.client.saveCache(session.data);
  session.begin();
  state = State::Idle;
  // A day that has blocks is done; show it. Otherwise start the morning flow.
  pending = session.blocks.empty() ? Step::Work : Step::Summary;
  if (retryStep != Step::None) {
    // Back online after Redo or Edit. Editing a day with no blocks starts by
    // picking. A plain refresh (Summary) just shows what the server has.
    if (retryStep != Step::Summary) pending = retryStep == Step::Block && session.blocks.empty() ? Step::Work : retryStep;
    retryStep = Step::None;
  }
}

void DayActivity::persist() {
  const Save what = saving;
  const day::Status status = what == Save::Picks ? session.client.putPicks(session.picks)
                                                 : session.client.putBlocks(session.blocks);
  if (status != day::Status::Ok) return fail(status);
  saving = Save::None;
  state = State::Idle;
  if (what == Save::Picks) {
    for (auto& t : session.data.todos) t.picked = session.isPicked(t.key);
    pending = Step::Block;
  } else {
    session.data.blocks = session.blocks;
    pending = Step::Summary;
  }
  session.client.saveCache(session.data);  // what the offline summary will show
}

// Each stage returns here. Going back (a cancelled result) steps back a stage;
// backing out of the first leaves the app.
void DayActivity::enter(const Step step) {
  switch (step) {
    case Step::Work:
      startActivityForResult(std::make_unique<DayPickActivity>(renderer, mappedInput, session, true),
                             [this](const ActivityResult& r) {
                               if (r.isCancelled) return finish();
                               pending = Step::Life;
                             });
      break;
    case Step::Life:
      startActivityForResult(std::make_unique<DayPickActivity>(renderer, mappedInput, session, false),
                             [this](const ActivityResult& r) {
                               if (r.isCancelled) {
                                 pending = Step::Work;
                                 return;
                               }
                               saving = Save::Picks;
                               state = State::Saving;
                             });
      break;
    case Step::Block:
      startActivityForResult(std::make_unique<DayTaskListActivity>(renderer, mappedInput, session),
                             [this](const ActivityResult& r) {
                               if (r.isCancelled) {
                                 pending = Step::Life;
                                 return;
                               }
                               saving = Save::Blocks;
                               state = State::Saving;
                             });
      break;
    case Step::Summary:
      startActivityForResult(std::make_unique<DayCalendarActivity>(renderer, mappedInput, session, cacheIsFallback),
                             [this](const ActivityResult& r) {
                               if (r.isCancelled) return finish();
                               const int action = std::get<MenuResult>(r.data).action;
                               // Refresh asks the server again, online or not.
                               if (action == 3) {
                                 retryStep = Step::Summary;
                                 pending = Step::Retry;
                                 return;
                               }
                               const Step wanted = action == 1 ? Step::Work : Step::Block;
                               if (fromCache) {
                                 // Needs the server: get back online first, then carry on.
                                 retryStep = wanted;
                                 pending = Step::Retry;
                               } else {
                                 pending = wanted;
                               }
                             });
      break;
    case Step::Retry:
      state = State::Loading;
      if (WiFi.status() == WL_CONNECTED) {
        requestUpdate();
      } else {
        shouldTearDownWifiOnExit = true;
        launchWifi();
      }
      break;
    case Step::None:
      break;
  }
}

void DayActivity::loop() {
  // Render the status first, then do the blocking network call.
  if (state == State::Loading) {
    requestUpdateAndWait();
    load();
    return;
  }
  if (state == State::Saving) {
    requestUpdateAndWait();
    persist();
    return;
  }
  if (pending != Step::None) {
    const Step step = pending;
    pending = Step::None;
    enter(step);
    return;
  }
  int x = 0;
  int y = 0;
  if (mappedInput.wasPressed(MappedInputManager::Button::Back)) {
    finish();
  } else if (state == State::Error && mappedInput.wasScreenTapped(x, y)) {
    // Retry whatever failed.
    state = saving == Save::None ? State::Loading : State::Saving;
    requestUpdate();
  }
}

void DayActivity::render(RenderLock&&) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto pageWidth = renderer.getScreenWidth();
  const auto midY = renderer.getScreenHeight() / 2;

  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageWidth, metrics.headerHeight}, "Start of day");

  switch (state) {
    case State::NeedsConfig:
      renderer.drawCenteredText(UI_12_FONT_ID, midY - 20, "No day server set", true, EpdFontFamily::BOLD);
      renderer.drawCenteredText(UI_10_FONT_ID, midY + 10, "Add /.crosspoint/day.json with a url");
      break;
    case State::Loading:
      renderer.drawCenteredText(UI_12_FONT_ID, midY, "Loading...");
      break;
    case State::Saving:
      renderer.drawCenteredText(UI_12_FONT_ID, midY, "Saving...");
      break;
    case State::Error:
      renderer.drawCenteredText(UI_12_FONT_ID, midY - 20, message.c_str(), true, EpdFontFamily::BOLD);
      renderer.drawCenteredText(UI_10_FONT_ID, midY + 10, "Tap to retry");
      break;
    case State::Idle:
      break;
  }

  const auto labels = mappedInput.mapLabels("Back", "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
