#pragma once

#include <string>
#include <vector>

#include "study/DailyPlanCore.h"

// The daily plan shown on Home: about 15 minutes in three steps. Progress is
// kept in /.crosspoint/today.txt and saved after every card, so leaving a step
// midway loses nothing.
namespace DailyPlan {

enum class Slot : uint8_t { Chinese, English, Compound };

struct Step {
  Slot slot = Slot::Chinese;
  std::string deck;   // study deck, "" for Compound
  std::string title;  // app name
  std::string text;   // what is left to do
  std::string brief;  // Compound: path of the brief, "" to open the app
  bool done = false;
};

// Steps for today; a missing deck leaves its step out. Also records the day
// in the week once every step is done.
std::vector<Step> build();

// Session limits for a study step, given what was already answered today.
srs::SessionLimits limitsFor(const std::string& deck, Slot slot);

void noteCard(Slot slot, const std::string& deck);
void markDone(Slot slot);
void markDone(Slot slot, const std::string& deck);
// Keep offering this brief today until it is read to the end.
void noteBrief(const std::string& path);

int cardsAnswered(Slot slot);

struct Week {
  bool known = false;  // false while the clock is not set
  bool days[7] = {};   // Monday first
  int today = 0;
  int count = 0;
};
Week week();

}  // namespace DailyPlan
