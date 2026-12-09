#pragma once
#include <algorithm>
#include <string>
#include <vector>

#include "day/DayClient.h"

namespace day {

// Everything the Start of Day screens share. Owned by DayActivity, which stays
// on the activity stack for as long as any screen holding a reference is alive.
struct Session {
  Client client;
  Day data;
  std::vector<std::string> picks;  // keys of the todos picked for today
  std::vector<Block> blocks;       // today's blocks, as being edited

  const Todo* todo(const std::string& key) const {
    const auto it = std::find_if(data.todos.begin(), data.todos.end(), [&](const Todo& t) { return t.key == key; });
    return it == data.todos.end() ? nullptr : &*it;
  }

  bool isPicked(const std::string& key) const { return std::find(picks.begin(), picks.end(), key) != picks.end(); }

  int pickedCount(const bool work) const {
    int n = 0;
    for (const auto& key : picks) {
      const Todo* t = todo(key);
      if (t && t->work == work) n++;
    }
    return n;
  }

  // Picks the todo, or unpicks it. False when it is not picked and its kind is full.
  bool togglePick(const Todo& t) {
    const auto it = std::find(picks.begin(), picks.end(), t.key);
    if (it != picks.end()) {
      picks.erase(it);
      return true;
    }
    if (pickedCount(t.work) >= PICKS_PER_KIND) return false;
    picks.push_back(t.key);
    return true;
  }

  // A new morning starts with nothing picked: any labels already in Linear are
  // yesterday's. A day that already has blocks shows what was picked for it.
  void begin() {
    picks.clear();
    blocks = data.blocks;
    if (blocks.empty()) return;
    for (const auto& t : data.todos)
      if (t.picked) picks.push_back(t.key);
  }

  // The blocks for one task row: a todo's key, or Lunch/Focus/Other by name.
  std::vector<const Block*> blocksFor(const std::string& id) const {
    std::vector<const Block*> out;
    for (const auto& b : blocks)
      if (b.key == id || (b.key.empty() && b.title == id)) out.push_back(&b);
    return out;
  }
};

}  // namespace day
