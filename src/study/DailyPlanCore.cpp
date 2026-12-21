#include "DailyPlanCore.h"

#include <algorithm>
#include <cstdlib>

namespace daily_plan {

namespace {
std::vector<int> numbers(const std::string& list) {
  std::vector<int> out;
  size_t start = 0;
  while (start < list.size()) {
    size_t end = list.find(',', start);
    if (end == std::string::npos) end = list.size();
    if (end > start) out.push_back(std::atoi(list.substr(start, end - start).c_str()));
    start = end + 1;
  }
  return out;
}

template <typename List>
std::string join(const List& list) {
  std::string out;
  for (const auto v : list) out += (out.empty() ? "" : ",") + std::to_string(v);
  return out;
}
}  // namespace

std::string serialize(const State& s) {
  return "day=" + std::to_string(s.day) + "\ndone=" + std::to_string(s.done) + "\ncards=" + join(s.cards) +
         "\nenglish=" + s.english + "\nbrief=" + s.brief + "\ndays=" + join(s.days) + "\n";
}

State parse(const std::string& text) {
  State s;
  size_t start = 0;
  while (start < text.size()) {
    size_t end = text.find('\n', start);
    if (end == std::string::npos) end = text.size();
    std::string line = text.substr(start, end - start);
    start = end + 1;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string key = line.substr(0, eq);
    const std::string value = line.substr(eq + 1);
    if (key == "day") s.day = static_cast<srs::Day>(std::atoi(value.c_str()));
    if (key == "done") s.done = static_cast<uint8_t>(std::atoi(value.c_str()) & ((1 << SLOT_COUNT) - 1));
    if (key == "english") s.english = value;
    if (key == "brief") s.brief = value;
    if (key == "cards") {
      const auto list = numbers(value);
      for (size_t i = 0; i < list.size() && i < s.cards.size(); ++i) {
        s.cards[i] = static_cast<uint8_t>(std::clamp(list[i], 0, CARDS_PER_STEP));
      }
    }
    if (key == "days") {
      for (const int d : numbers(value)) {
        if (d > 0 && d <= UINT16_MAX && s.days.size() < 7) s.days.push_back(static_cast<srs::Day>(d));
      }
    }
  }
  return s;
}

void rollTo(State& s, const srs::Day today) {
  if (s.day != today) {
    s.day = today;
    s.done = 0;
    s.cards.fill(0);
    s.english.clear();
    s.brief.clear();
  }
  const srs::Day monday = weekStart(today);
  s.days.erase(std::remove_if(s.days.begin(), s.days.end(),
                              [monday, today](const srs::Day d) { return d < monday || d > today; }),
               s.days.end());
}

int weekday(const srs::Day day) { return (day + 3) % 7; }  // day 0 was a Thursday

srs::Day weekStart(const srs::Day day) {
  const int wd = weekday(day);
  return day >= wd ? static_cast<srs::Day>(day - wd) : 0;
}

Budget budget(const int due, const int unseen, const int newToday, const int answered) {
  const int left = std::max(0, CARDS_PER_STEP - answered);
  Budget b;
  b.fresh = std::max(0, std::min({left - due, NEW_PER_STEP - newToday, unseen}));
  b.reviews = std::min(due, left - b.fresh);
  return b;
}

}  // namespace daily_plan
