#include "DayTaskListActivity.h"

#include <cstdio>

#include "DayCalendarActivity.h"
#include "MappedInputManager.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;

DayTaskListActivity::DayTaskListActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                         day::Session& session)
    : UiListActivity("DayTasks", renderer, mappedInput), session(session) {}

void DayTaskListActivity::onEnter() {
  UiListActivity::onEnter();
  app.on(ACTION_SAVE, &DayTaskListActivity::onSave, this);

  // Work first, then life, as picked; the three free-form kinds come last.
  for (const bool work : {true, false})
    for (const auto& key : session.picks) {
      const day::Todo* t = session.todo(key);
      if (t && t->work == work) tasks.push_back({t->key, t->title, t->project});
    }
  for (const char* name : {"Lunch", "Focus", "Other"}) tasks.push_back({name, name, ""});
  times.resize(tasks.size());
  items.reserve(tasks.size());
  rebuildRows();
}

void DayTaskListActivity::rebuildRows() {
  items.clear();
  for (size_t i = 0; i < tasks.size(); i++) {
    times[i].clear();
    for (const day::Block* b : session.blocksFor(tasks[i].id)) {
      char range[16];
      snprintf(range, sizeof(range), "%02d:%02d-%02d:%02d", b->start / 60, b->start % 60, b->end / 60, b->end % 60);
      if (!times[i].empty()) times[i] += ", ";
      times[i] += range;
    }
    fui::ListItem item;
    item.label = tasks[i].title.c_str();
    item.subtitle = times[i].empty() ? (tasks[i].sub.empty() ? "not placed" : tasks[i].sub.c_str()) : times[i].c_str();
    item.toggle = true;
    item.toggleChecked = !times[i].empty();
    item.actionValue = static_cast<int16_t>(i);
    items.push_back(item);
  }
}

void DayTaskListActivity::activateIndex(const int index) {
  if (index < 0 || index >= static_cast<int>(tasks.size())) return;
  app.clearTapFlash();  // the calendar takes over the screen
  startActivityForResult(
      std::make_unique<DayCalendarActivity>(renderer, mappedInput, session, tasks[index].id, tasks[index].title),
      [this](const ActivityResult&) {
        {
          RenderLock lock(*this);
          rebuildRows();
        }
        requestUpdate();
      });
}

void DayTaskListActivity::onSave(const fui::ActionEvent&, void* user) {
  auto* self = static_cast<DayTaskListActivity*>(user);
  self->app.clearTapFlash();
  self->setResult(MenuResult{.action = 1});
  finish();
}

void DayTaskListActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(fui::Insets{
      static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
      static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height)), static_cast<int16_t>(safe.x)});

  screen.button("Save", ACTION_SAVE, 0, fui::StateNormal, fui::LayoutAnchor::Bottom);

  fui::ListProps props;
  props.items = items.data();
  props.count = static_cast<uint16_t>(items.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  props.labelText = screen.theme().smallText;
  props.labelText.maxLines = 2;
  syncListViewport(screen, props);
  screen.list(props);
}
