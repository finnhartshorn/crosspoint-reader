#include "DayPickActivity.h"

#include <cstdio>

#include "MappedInputManager.h"
#include "components/UITheme.h"

namespace fui = freeink::ui;

DayPickActivity::DayPickActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, day::Session& session,
                                 const bool work)
    : UiListActivity("DayPick", renderer, mappedInput), session(session), work(work) {}

void DayPickActivity::onEnter() {
  UiListActivity::onEnter();
  app.on(ACTION_DONE, &DayPickActivity::onDone, this);

  // Sized once: the lists never change while this screen is open, so repaints
  // reuse the same storage and allocate nothing.
  for (const auto& t : session.data.todos)
    if (t.work == work) todos.push_back(&t);
  subtitles.reserve(todos.size());
  items.reserve(todos.size());
  for (const auto* t : todos) {
    subtitles.push_back(t->due.empty() ? t->project : t->project + " - due " + t->due);
  }
  rebuildRows();
}

void DayPickActivity::rebuildRows() {
  items.clear();
  const bool full = session.pickedCount(work) >= day::PICKS_PER_KIND;
  for (size_t i = 0; i < todos.size(); i++) {
    fui::ListItem item;
    item.label = todos[i]->title.c_str();
    item.subtitle = subtitles[i].c_str();
    item.toggle = true;
    item.toggleChecked = session.isPicked(todos[i]->key);
    // Once three are picked, only those can be touched (to unpick them).
    item.enabled = item.toggleChecked || !full;
    item.actionValue = static_cast<int16_t>(i);
    items.push_back(item);
  }
  snprintf(title, sizeof(title), "%s: top three  %d/%d", work ? "Work" : "Life", session.pickedCount(work),
           day::PICKS_PER_KIND);
}

void DayPickActivity::activateIndex(const int index) {
  if (index < 0 || index >= static_cast<int>(todos.size())) return;
  {
    RenderLock lock(*this);
    session.togglePick(*todos[index]);
    rebuildRows();
  }
  requestUpdate();
}

void DayPickActivity::onDone(const fui::ActionEvent&, void* user) {
  auto* self = static_cast<DayPickActivity*>(user);
  self->app.clearTapFlash();  // leaving the screen
  self->setResult(MenuResult{.action = 1});
  finish();
}

void DayPickActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(fui::Insets{
      static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
      static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height)), static_cast<int16_t>(safe.x)});

  // Reserved from the bottom first, so the list fills what is left above it.
  screen.button("Done", ACTION_DONE, 0, fui::StateNormal, fui::LayoutAnchor::Bottom);

  fui::ListProps props;
  props.items = items.data();
  props.count = static_cast<uint16_t>(items.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;  // physical buttons stay in loop()
  props.labelText = screen.theme().smallText;
  props.labelText.maxLines = 2;
  syncListViewport(screen, props);
  screen.list(props);
}
