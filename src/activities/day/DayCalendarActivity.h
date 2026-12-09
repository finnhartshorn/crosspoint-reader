#pragma once
#include <string>

#include "DaySession.h"
#include "activities/Activity.h"
#include "components/UiAppHost.h"

// The day from 08:00 to 18:00, drawn as a calendar: a time gutter and one
// column. Blocks are solid boxes whose height is their length, with the title
// wrapped inside; meetings are outlined cards drawn over them.
//  - Placing a task: tap a start row, then an end row, to add a block. Tapping
//    a row that holds a block removes it.
//  - Summary (no task): read-only, with Redo picks and Edit blocks buttons
//    (Redo, Edit, Refresh) that return 1, 2 and 3 to DayActivity.
class DayCalendarActivity final : public Activity, private UiAppHost {
 public:
  // Placing `id` (shown as `title`).
  DayCalendarActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, day::Session& session, std::string id,
                      std::string title);
  // The summary; `offline` when it is showing the cached day.
  DayCalendarActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, day::Session& session, bool offline);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  static constexpr freeink::ui::ActionId ACTION_SLOT = 1;
  static constexpr freeink::ui::ActionId ACTION_REDO = 2;
  static constexpr freeink::ui::ActionId ACTION_EDIT = 3;
  static constexpr freeink::ui::ActionId ACTION_REFRESH = 4;
  // 20 half-hour rows plus the two summary buttons fit the app's 24 interactions.
  static constexpr int ROWS = (day::DAY_END - day::DAY_START) / day::SLOT_MINUTES;

  static void screenFn(UiScreen& screen, void* user);
  static void onSlot(const freeink::ui::ActionEvent& event, void* user);
  static void onButton(const freeink::ui::ActionEvent& event, void* user);
  void buildScreen(UiScreen& screen);
  void slotTapped(int index);
  void updateTitle();
  void cancel();

  day::Session& session;
  const bool summary;
  const bool offline;
  const std::string id;
  const std::string taskTitle;
  int anchor = -1;  // row where the block being placed starts, or -1
  char title[64] = {0};
};
