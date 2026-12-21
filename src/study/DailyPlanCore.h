#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "study/SrsScheduler.h"

// Rules and saved state of the daily plan (Chinese, English, one Compound
// brief). Pure C++ like SrsScheduler, so it runs in host unit tests.
namespace daily_plan {

constexpr int SLOT_COUNT = 3;
constexpr int CARDS_PER_STEP = 12;  // about 5 minutes
constexpr int NEW_PER_STEP = 5;
constexpr int WEEK_GOAL = 4;  // days per week

struct State {
  srs::Day day = 0;                         // the day the fields below belong to
  uint8_t done = 0;                         // bit per slot
  std::array<uint8_t, SLOT_COUNT> cards{};  // planned cards answered today
  std::string english;                      // deck of the English slot, fixed once started
  std::string brief;                        // file name of today's Compound brief
  std::vector<srs::Day> days;               // finished days of this week

  bool isDone(int slot) const { return (done >> slot) & 1; }
};

// Text form: one "key=value" per line. parse() ignores what it cannot read.
std::string serialize(const State& s);
State parse(const std::string& text);

// Move to `today`: clears the day's fields and drops days of earlier weeks.
void rollTo(State& s, srs::Day today);

// 0 Monday .. 6 Sunday.
int weekday(srs::Day day);
srs::Day weekStart(srs::Day day);

// Cards left in a step. Due reviews come first; new cards only fill the room
// they leave, so a backlog stops new cards until it is cleared.
struct Budget {
  int reviews = 0;
  int fresh = 0;
  int total() const { return reviews + fresh; }
};
Budget budget(int due, int unseen, int newToday, int answered);

}  // namespace daily_plan
