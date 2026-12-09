#pragma once
#include <string>
#include <vector>

#include "DaySession.h"
#include "activities/UiListActivity.h"

// Step one of blocking: every picked todo, plus Lunch, Focus and Other, as
// rows. Tapping one opens the calendar to place it. Save returns to DayActivity.
class DayTaskListActivity final : public UiListActivity {
 public:
  DayTaskListActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, day::Session& session);

  void onEnter() override;

 private:
  static constexpr freeink::ui::ActionId ACTION_SAVE = ACTION_USER;

  struct Task {
    std::string id;  // a todo's key, or Lunch/Focus/Other
    std::string title;
    std::string sub;  // project, until it has times
  };

  int listCount() const override { return static_cast<int>(items.size()); }
  const char* headerTitle() const override { return "Block the day"; }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  static void onSave(const freeink::ui::ActionEvent& event, void* user);
  void rebuildRows();

  day::Session& session;
  std::vector<Task> tasks;
  std::vector<std::string> times;  // "09:00-10:30, 14:00-15:00" per task
  std::vector<freeink::ui::ListItem> items;
};
