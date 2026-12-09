#include "DayCalendarActivity.h"

#include <algorithm>
#include <cstdio>

#include "MappedInputManager.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;

namespace {
constexpr int GUTTER = 36;  // hour labels: "08", "09", ...
constexpr int EDGE = 6;     // right margin
constexpr int CARD = 14;    // meetings are drawn this far in from each side, over the blocks
}  // namespace

DayCalendarActivity::DayCalendarActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                         day::Session& session, std::string id, std::string title)
    : Activity("DayCalendar", renderer, mappedInput),
      UiAppHost(renderer),
      session(session),
      summary(false),
      offline(false),
      id(std::move(id)),
      taskTitle(std::move(title)) {}

DayCalendarActivity::DayCalendarActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                         day::Session& session, const bool offline)
    : Activity("DaySummary", renderer, mappedInput),
      UiAppHost(renderer),
      session(session),
      summary(true),
      offline(offline) {}

void DayCalendarActivity::onEnter() {
  Activity::onEnter();
  resetUi();
  app.on(ACTION_SLOT, &DayCalendarActivity::onSlot, this);
  app.on(ACTION_REDO, &DayCalendarActivity::onButton, this);
  app.on(ACTION_EDIT, &DayCalendarActivity::onButton, this);
  app.on(ACTION_REFRESH, &DayCalendarActivity::onButton, this);
  app.setScreen(&DayCalendarActivity::screenFn, this);
  if (summary) {
    snprintf(title, sizeof(title), "%s  %s", offline ? "Offline" : "Today", session.data.date.c_str());
  } else {
    updateTitle();
  }
  requestUpdate();
}

void DayCalendarActivity::updateTitle() {
  snprintf(title, sizeof(title), "%s - tap the %s", taskTitle.c_str(), anchor < 0 ? "start" : "end");
}

void DayCalendarActivity::cancel() {
  ActivityResult cancelled;
  cancelled.isCancelled = true;
  setResult(std::move(cancelled));
  finish();
}

void DayCalendarActivity::loop() {
  const auto route = routeTouch(mappedInput);
  if (route.routed && app.invalidated()) requestUpdate();
  if (route) return;
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) cancel();
}

void DayCalendarActivity::onSlot(const fui::ActionEvent& event, void* user) {
  static_cast<DayCalendarActivity*>(user)->slotTapped(event.value);
}

void DayCalendarActivity::onButton(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<DayCalendarActivity*>(user);
  self->app.clearTapFlash();  // leaving the screen
  self->setResult(MenuResult{.action = event.action == ACTION_REDO ? 1 : event.action == ACTION_EDIT ? 2 : 3});
  finish();
}

void DayCalendarActivity::slotTapped(const int index) {
  if (summary || index < 0 || index >= ROWS) return;
  const int from = day::DAY_START + index * day::SLOT_MINUTES;

  if (anchor < 0) {
    // A row that holds a block removes it; an empty row starts a new one.
    {
      RenderLock lock;
      const auto it = std::find_if(session.blocks.begin(), session.blocks.end(),
                                   [&](const day::Block& b) { return b.end > from && b.start <= from; });
      if (it != session.blocks.end()) {
        session.blocks.erase(it);
      } else {
        anchor = index;
      }
      updateTitle();
    }
    requestUpdate();
    return;
  }

  const int first = std::min(anchor, index);
  const int last = std::max(anchor, index);
  day::Block block;
  block.start = static_cast<int16_t>(day::DAY_START + first * day::SLOT_MINUTES);
  block.end = static_cast<int16_t>(day::DAY_START + (last + 1) * day::SLOT_MINUTES);
  const day::Todo* t = session.todo(id);
  block.title = t ? t->title : id;
  block.key = t ? t->key : "";
  {
    RenderLock lock;
    session.blocks.push_back(std::move(block));
    anchor = -1;
  }
  app.clearTapFlash();  // back to the task list
  finish();
}

void DayCalendarActivity::screenFn(UiScreen& screen, void* user) {
  static_cast<DayCalendarActivity*>(user)->buildScreen(screen);
}

void DayCalendarActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(fui::Insets{
      static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
      static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height)), static_cast<int16_t>(safe.x)});

  if (summary) {
    // One short row of three buttons, so the calendar keeps the rest.
    const auto& theme = screen.theme();
    const fui::Rect row = screen.takeBottom(theme.minTouchSize, theme.spaceSm);
    constexpr int16_t SPACE = 8;
    const int16_t width = static_cast<int16_t>((row.width - 2 * SPACE) / 3);
    fui::ButtonProps props;
    props.text = theme.bodyText;
    props.styles = theme.button;
    const char* labels[3] = {"Redo", "Edit", "Refresh"};
    const freeink::ui::ActionId actions[3] = {ACTION_REDO, ACTION_EDIT, ACTION_REFRESH};
    for (int i = 0; i < 3; i++) {
      props.label = labels[i];
      props.action = actions[i];
      screen.button(props, fui::Rect{static_cast<int16_t>(row.x + i * (width + SPACE)), row.y, width, row.height});
    }
  }

  const fui::Rect body = screen.body();
  auto& target = screen.target();
  const fui::TextStyle small = screen.theme().smallText;
  const int lineH = target.lineHeight(small.font);

  // The day fills the body: minute -> y.
  const int gridY = body.y + 4;
  const int gridH = body.height - 8;
  const auto yAt = [&](const int minute) {
    return static_cast<int16_t>(gridY + (minute - day::DAY_START) * gridH / (day::DAY_END - day::DAY_START));
  };
  const int colsX = body.x + GUTTER;
  const int colsW = body.width - GUTTER - EDGE;

  // Hour and half-hour lines, with the hour labelled.
  for (int i = 0; i <= ROWS; i++) {
    const int minute = day::DAY_START + i * day::SLOT_MINUTES;
    const bool hour = minute % 60 == 0;
    const int16_t y = yAt(minute);
    target.fill(fui::Rect{static_cast<int16_t>(colsX), y, static_cast<int16_t>(colsW), 1},
                fui::Paint::solid(hour ? fui::Color::DarkGray : fui::Color::LightGray));
    if (hour) {
      char label[8];
      snprintf(label, sizeof(label), "%02d", minute / 60);
      target.text(fui::Rect{static_cast<int16_t>(body.x + 4), static_cast<int16_t>(y + 2),
                            static_cast<int16_t>(GUTTER - 6), static_cast<int16_t>(lineH)},
                  label, small);
    }
  }

  // Where a meeting's card is drawn, as y of its top and bottom. False when it is
  // not on the grid. Blocks use this to keep their titles clear of the cards.
  const auto meetingY = [&](const day::Span& e, int& top, int& bottom) {
    if (e.allDay || e.end <= day::DAY_START || e.start >= day::DAY_END) return false;
    const int y1 = yAt(std::max<int>(e.start, day::DAY_START));
    const int y2 = yAt(std::min<int>(e.end, day::DAY_END));
    top = y1 + 1;
    bottom = top + std::max(y2 - y1 - 2, 4);
    return true;
  };

  // The part of a block's box where its title can be read: the first stretch,
  // from the top, that no meeting card covers and that fits a line. A block
  // that a meeting covers completely keeps its title at the top, hidden.
  const auto titleBand = [&](const fui::Rect& box) {
    const int need = lineH + 4;
    const int bottom = box.y + box.height;
    int cursor = box.y;
    while (cursor + need <= bottom) {
      int top = 0;
      int under = 0;
      bool covered = false;
      for (const auto& e : session.data.events)
        if (meetingY(e, top, under) && top <= cursor && under > cursor) {
          cursor = under;  // below this card
          covered = true;
        }
      if (covered) continue;
      int end = bottom;  // the free stretch runs until the next card, or the block's end
      for (const auto& e : session.data.events)
        if (meetingY(e, top, under) && top > cursor && top < end) end = top;
      if (end - cursor >= need)
        return fui::Rect{box.x, static_cast<int16_t>(cursor), box.width, static_cast<int16_t>(end - cursor)};
      cursor = end;  // a sliver between cards; carry on past it
    }
    return box;
  };

  // Blocks: solid boxes across the column. Lunch is grey with an outline so it
  // reads as time off.
  for (const auto& b : session.blocks) {
    if (b.end <= day::DAY_START || b.start >= day::DAY_END) continue;
    const int16_t y1 = yAt(std::max<int>(b.start, day::DAY_START));
    const int16_t y2 = yAt(std::min<int>(b.end, day::DAY_END));
    const fui::Rect box{static_cast<int16_t>(colsX), static_cast<int16_t>(y1 + 1), static_cast<int16_t>(colsW),
                        static_cast<int16_t>(std::max(y2 - y1 - 2, 4))};
    const bool lunch = b.key.empty() && b.title == "Lunch";
    target.fill(box, fui::Paint::solid(lunch ? fui::Color::LightGray : fui::Color::Black), 5);
    if (lunch) target.stroke(box, fui::Paint::solid(fui::Color::Black), 2, 5);
    fui::TextStyle style = small;
    style.color = lunch ? fui::Color::Black : fui::Color::White;
    const fui::Rect band = titleBand(box);
    style.maxLines = static_cast<uint8_t>(std::clamp((band.height - 4) / std::max(lineH, 1), 1, 8));
    target.text(fui::Rect{static_cast<int16_t>(band.x + 8), static_cast<int16_t>(band.y + 2),
                          static_cast<int16_t>(band.width - 16), static_cast<int16_t>(band.height - 4)},
                b.title.c_str(), style);
  }

  // Meetings: white outlined cards drawn over the blocks, inset from each side
  // so a block behind one still shows around it.
  for (const auto& e : session.data.events) {
    int top = 0;
    int bottom = 0;
    if (!meetingY(e, top, bottom)) continue;
    const fui::Rect box{static_cast<int16_t>(colsX + CARD), static_cast<int16_t>(top),
                        static_cast<int16_t>(colsW - 2 * CARD), static_cast<int16_t>(bottom - top)};
    target.fill(box, fui::Paint::solid(fui::Color::White), 3);
    target.stroke(box, fui::Paint::solid(fui::Color::DarkGray), 2, 3);
    fui::TextStyle style = small;
    style.maxLines = static_cast<uint8_t>(std::clamp((box.height - 4) / std::max(lineH, 1), 1, 8));
    target.text(fui::Rect{static_cast<int16_t>(box.x + 6), static_cast<int16_t>(box.y + 2),
                          static_cast<int16_t>(box.width - 12), static_cast<int16_t>(box.height - 4)},
                e.title.c_str(), style);
  }

  // The start of a block being placed.
  if (anchor >= 0) {
    const int minute = day::DAY_START + anchor * day::SLOT_MINUTES;
    const int16_t y1 = yAt(minute);
    const int16_t y2 = yAt(minute + day::SLOT_MINUTES);
    const fui::Rect box{static_cast<int16_t>(colsX), static_cast<int16_t>(y1 + 1), static_cast<int16_t>(colsW),
                        static_cast<int16_t>(std::max(y2 - y1 - 2, 4))};
    target.stroke(box, fui::Paint::solid(fui::Color::Black), 3, 5);
    target.text(fui::Rect{static_cast<int16_t>(box.x + 8), box.y, static_cast<int16_t>(box.width - 16), box.height},
                "start - tap the end", small);
  }

  // One touch target per half-hour row, across the whole width.
  if (!summary) {
    for (int i = 0; i < ROWS; i++) {
      const int minute = day::DAY_START + i * day::SLOT_MINUTES;
      const int16_t y1 = yAt(minute);
      const int16_t y2 = yAt(minute + day::SLOT_MINUTES);
      screen.frame().hit(fui::Rect{static_cast<int16_t>(body.x), y1, static_cast<int16_t>(body.width),
                                   static_cast<int16_t>(y2 - y1)},
                         ACTION_SLOT, static_cast<int16_t>(i), fui::InputTouch);
    }
  }
}

void DayCalendarActivity::render(RenderLock&&) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight}, title);
  renderUi();
  const auto labels = mappedInput.mapLabels("Back", "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
