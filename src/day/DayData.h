#pragma once
#include <cstdint>
#include <string>
#include <vector>

// The Start of Day model, as served by the day API (see the ha-streamdeck
// trmnl crate). Times are minutes after local midnight.
namespace day {

struct Todo {
  std::string key;  // "ABC-123"
  std::string title;
  std::string project;
  std::string due;  // "3 Dec", or empty
  bool work = false;
  bool picked = false;
};

// Something already on the calendar.
struct Span {
  int16_t start = 0;
  int16_t end = 0;
  std::string title;
  bool allDay = false;
};

// A block of the day: a todo (key set) or Lunch/Focus/Other (key empty).
struct Block {
  int16_t start = 0;
  int16_t end = 0;
  std::string title;
  std::string key;
};

struct Day {
  std::string date;
  std::vector<Todo> todos;
  std::vector<Span> events;
  std::vector<Block> blocks;
};

constexpr int PICKS_PER_KIND = 3;
constexpr int SLOT_MINUTES = 30;
constexpr int DAY_START = 8 * 60;
constexpr int DAY_END = 18 * 60;

}  // namespace day
