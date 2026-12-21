#include "DailyPlan.h"

#include <HalStorage.h>
#include <Logging.h>

#include <algorithm>
#include <cstdlib>

#include "study/StudyDeck.h"
#include "study/StudySeed.h"

namespace {
constexpr char STATE_PATH[] = "/.crosspoint/today.txt";
constexpr char STATE_TMP_PATH[] = "/.crosspoint/today.txt.new";
constexpr char COMPOUND_DIR[] = "/.crosspoint/compound";
constexpr char INDEX_PATH[] = "/.crosspoint/compound/index.txt";
constexpr char READ_PATH[] = "/.crosspoint/compound/read.txt";
constexpr char LAST_SYNC_PATH[] = "/.crosspoint/compound/last_sync.txt";
constexpr int BRIEF_MAX_AGE = 2;  // days; the Compound app keeps three days

// This module is the only writer of STATE_PATH, so the copy in RAM is current.
daily_plan::State state;
bool stateLoaded = false;

int index(const DailyPlan::Slot slot) { return static_cast<int>(slot); }

// Without a clock the plan lives in RAM only (day 0) and starts over on boot.
void refresh() {
  const srs::Day today = StudyDeck::today();
  if (!stateLoaded && today > 0) {
    std::string text;
    if (Storage.exists(STATE_PATH) && Storage.readFileToString("PLAN", STATE_PATH, 512, text)) {
      state = daily_plan::parse(text);
    }
    stateLoaded = true;
  }
  daily_plan::rollTo(state, today);
}

void save() {
  if (state.day == 0) return;
  const std::string text = daily_plan::serialize(state);
  if (!Storage.writeFile(STATE_TMP_PATH, String(text.c_str())) || !Storage.replaceFile(STATE_TMP_PATH, STATE_PATH)) {
    LOG_ERR("PLAN", "Failed to save %s", STATE_PATH);
  }
}

std::string plural(const int n, const char* one, const char* many) {
  return std::to_string(n) + " " + (n == 1 ? one : many);
}

std::string budgetText(const daily_plan::Budget& b) {
  if (b.fresh == 0) return plural(b.reviews, "review", "reviews");
  if (b.reviews == 0) return std::to_string(b.fresh) + " new";
  return plural(b.reviews, "review", "reviews") + ", " + std::to_string(b.fresh) + " new";
}

void addStudyStep(std::vector<DailyPlan::Step>& steps, const DailyPlan::Slot slot, const std::string& deck,
                  const char* title, const StudyDeck::Summary& sum) {
  DailyPlan::Step step;
  step.slot = slot;
  step.deck = deck;
  step.title = title;
  const int answered = state.cards[index(slot)];
  const auto left = daily_plan::budget(sum.due, sum.unseen, sum.newToday, answered);
  // Nothing due and nothing new counts as done.
  step.done = state.isDone(index(slot)) || left.total() == 0;
  if (!step.done) {
    step.text = budgetText(left);
  } else {
    step.text = answered > 0 ? plural(answered, "card", "cards") : "Nothing due";
  }
  steps.push_back(std::move(step));
}

// Phrases first; once every phrase has been introduced, IELTS takes over.
void addEnglishStep(std::vector<DailyPlan::Step>& steps) {
  StudyDeck::Summary phrases;
  StudyDeck::Summary ielts;
  const bool hasPhrases = StudyDeck::summary("phrases", phrases);
  const bool started = !state.english.empty();
  const bool usePhrases = hasPhrases && (started ? state.english == "phrases" : phrases.unseen > 0);
  if (usePhrases) {
    addStudyStep(steps, DailyPlan::Slot::English, "phrases", "Phrases", phrases);
  } else if (StudyDeck::summary("ielts", ielts)) {
    addStudyStep(steps, DailyPlan::Slot::English, "ielts", "IELTS", ielts);
  }
}

srs::Day dayOf(const std::string& iso) {
  if (iso.size() < 10) return 0;
  return srs::dayFromDate(std::atoi(iso.substr(0, 4).c_str()), std::atoi(iso.substr(5, 2).c_str()),
                          std::atoi(iso.substr(8, 2).c_str()));
}

// Today's brief: the one already started, else the newest unread idea, else
// the newest unread markets brief. Before today's sync an older brief is not
// offered: the step opens Compound, which syncs by itself.
void addCompoundStep(std::vector<DailyPlan::Step>& steps) {
  DailyPlan::Step step;
  step.slot = DailyPlan::Slot::Compound;
  step.title = "Compound";
  step.done = state.isDone(index(step.slot));
  step.text = step.done ? "1 brief read" : "Get today's brief";

  std::string text;
  if (Storage.exists(INDEX_PATH)) Storage.readFileToString("PLAN", INDEX_PATH, 16 * 1024, text);
  std::string read;
  if (Storage.exists(READ_PATH)) Storage.readFileToString("PLAN", READ_PATH, 2048, read);
  std::string bestDate;
  bool bestIdea = false;
  size_t start = 0;
  while (start < text.size()) {
    size_t end = text.find('\n', start);
    if (end == std::string::npos) end = text.size();
    // file \t type \t date \t title \t ...
    std::vector<std::string> cols;
    StudyDeck::splitFields(text.data() + start, end - start, cols);
    start = end + 1;
    if (cols.size() < 4 || cols[0].size() < 6 || cols[0][0] == '#') continue;
    const std::string name = cols[0].substr(0, cols[0].find_last_of('.')) + ".cb";
    const std::string path = std::string(COMPOUND_DIR) + "/" + name;
    if (!state.brief.empty() && name == state.brief && Storage.exists(path.c_str())) {
      step.brief = path;
      step.text = cols[3];
      bestDate.clear();
      break;
    }
    if (step.done) continue;
    if (state.day > 0 && dayOf(cols[2]) + BRIEF_MAX_AGE < state.day) continue;
    if (read.find(name + "\n") != std::string::npos || !Storage.exists(path.c_str())) continue;
    const bool idea = cols[1] != "news";
    const bool better = bestDate.empty() || (idea && !bestIdea) || (idea == bestIdea && cols[2] > bestDate);
    if (!better) continue;
    bestDate = cols[2];
    bestIdea = idea;
    step.brief = path;
    step.text = cols[3];
  }
  const bool started = !state.brief.empty() && !step.brief.empty() && bestDate.empty();
  if (!step.done && !started && state.day > 0) {
    std::string last;
    if (Storage.exists(LAST_SYNC_PATH)) Storage.readFileToString("PLAN", LAST_SYNC_PATH, 64, last);
    const bool synced = dayOf(last) == state.day;
    if (synced && step.brief.empty()) {
      // Nothing new in the feed: do not hold the day back.
      step.done = true;
      step.text = "No new brief";
    } else if (!synced && !step.brief.empty() && dayOf(bestDate) != state.day) {
      step.brief.clear();
      step.text = "Get today's brief";
    }
  }
  steps.push_back(std::move(step));
}
}  // namespace

namespace DailyPlan {

std::vector<Step> build() {
  refresh();
  StudySeed::ensureDecks();
  std::vector<Step> steps;
  StudyDeck::Summary chinese;
  if (StudyDeck::summary("chinese", chinese)) addStudyStep(steps, Slot::Chinese, "chinese", "Chinese", chinese);
  addEnglishStep(steps);
  addCompoundStep(steps);

  const bool allDone = std::all_of(steps.begin(), steps.end(), [](const Step& s) { return s.done; });
  if (allDone && state.day > 0 && std::find(state.days.begin(), state.days.end(), state.day) == state.days.end()) {
    state.days.push_back(state.day);
    save();
  }
  return steps;
}

srs::SessionLimits limitsFor(const std::string& deck, const Slot slot) {
  refresh();
  StudyDeck::Summary sum;
  StudyDeck::summary(deck, sum);
  const auto left = daily_plan::budget(sum.due, sum.unseen, sum.newToday, state.cards[index(slot)]);
  srs::SessionLimits limits;
  limits.maxReviews = static_cast<uint16_t>(left.reviews);
  limits.newPerDay = static_cast<uint16_t>(sum.newToday + left.fresh);
  return limits;
}

void noteCard(const Slot slot, const std::string& deck) {
  refresh();
  auto& cards = state.cards[index(slot)];
  if (cards < daily_plan::CARDS_PER_STEP) ++cards;
  if (slot == Slot::English) state.english = deck;
  save();
}

void markDone(const Slot slot) {
  refresh();
  if (state.isDone(index(slot))) return;
  state.done |= static_cast<uint8_t>(1U << index(slot));
  save();
}

void markDone(const Slot slot, const std::string& deck) {
  refresh();
  if (slot == Slot::English) state.english = deck;
  markDone(slot);
}

void noteBrief(const std::string& path) {
  refresh();
  const std::string name = path.substr(path.find_last_of('/') + 1);
  if (state.brief == name) return;
  state.brief = name;
  save();
}

int cardsAnswered(const Slot slot) {
  refresh();
  return state.cards[index(slot)];
}

Week week() {
  refresh();
  Week w;
  if (state.day == 0) return w;
  w.known = true;
  w.today = daily_plan::weekday(state.day);
  for (const srs::Day d : state.days) w.days[daily_plan::weekday(d)] = true;
  w.count = static_cast<int>(state.days.size());
  return w;
}

}  // namespace DailyPlan
