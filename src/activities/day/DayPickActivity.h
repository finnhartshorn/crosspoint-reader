#pragma once
#include <string>
#include <vector>

#include "DaySession.h"
#include "activities/UiListActivity.h"

// Picks up to three todos of one kind (work, or life). Done returns to
// DayActivity; Back steps back a stage.
class DayPickActivity final : public UiListActivity {
 public:
  DayPickActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, day::Session& session, bool work);

  void onEnter() override;

 private:
  static constexpr freeink::ui::ActionId ACTION_DONE = ACTION_USER;

  int listCount() const override { return static_cast<int>(items.size()); }
  const char* headerTitle() const override { return title; }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  static void onDone(const freeink::ui::ActionEvent& event, void* user);
  void rebuildRows();

  day::Session& session;
  const bool work;
  // Row storage lives with the activity: ListItem holds raw pointers into it.
  std::vector<const day::Todo*> todos;
  std::vector<std::string> subtitles;
  std::vector<freeink::ui::ListItem> items;
  char title[40] = {0};
};
