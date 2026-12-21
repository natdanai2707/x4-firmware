#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "activities/Activity.h"
#include "study/DailyPlan.h"
#include "study/StudyDeck.h"
#include "study/StudyFont.h"

// One review session over a StudyDeck: due cards, then new cards. Front, tap
// to show the back, then grade Again / Good / Easy. Progress is saved after
// every answer, so leaving midway loses nothing. As a step of the daily plan it
// is limited to the step's cards and closes by itself after the last one.
class StudySessionActivity final : public Activity {
 public:
  StudySessionActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string deckName, std::string title,
                       std::optional<DailyPlan::Slot> planSlot = std::nullopt);
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  enum class Phase { NoDeck, NothingDue, Front, Back, Done };

  void loadCurrentCard();
  void answer(srs::Grade grade);
  int answerZoneAt(int x, int y) const;  // 0 Again, 1 Good, 2 Easy, -1 none
  void renderFront(int top, int width);
  void renderBack(int top, int width);
  void renderMessage(int top, int width, const char* title, const std::string& body);
  std::string nextDueText() const;
  std::string intervalText(srs::Grade grade) const;  // when the card comes back
  void renderProgress(int y, int width);
  // Font for a card field: the study font when the text needs it, else built-in.
  int fontFor(const std::string& text, bool front) const;

  std::unique_ptr<StudyDeck> deck;
  const std::string deckName;
  const std::string title;
  const std::optional<DailyPlan::Slot> planSlot;
  Phase phase = Phase::Front;
  srs::Day today = 0;
  std::vector<uint16_t> queue;  // card indexes; Again re-appends
  size_t position = 0;
  size_t plannedCount = 0;  // size of the plan before any Again
  uint16_t reviewed = 0;
  int dueCount = 0;    // reviews in the plan
  int newCount = 0;    // new cards in the plan
  int graded[3] = {};  // answers given: Again, Good, Easy
  std::vector<std::string> fields;
  // Loaded on the first card that needs them.
  std::unique_ptr<StudyFont> cjkFont;
  std::unique_ptr<StudyFont> thaiFont;
  bool cjkTried = false;
  bool thaiTried = false;
};
