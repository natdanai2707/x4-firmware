#pragma once

#include <optional>
#include <string>
#include <vector>

#include "activities/Activity.h"
#include "study/DailyPlan.h"

// Runs the daily plan: opens the next open step, shows a short "done" screen
// after each one, and a summary after the last. Stopping is always possible;
// Home then offers to continue.
class TodayActivity final : public Activity {
 public:
  // `first` opens that step instead of the next open one. `bookPath` is the
  // book offered at the end, "" for none.
  TodayActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string bookPath,
                std::optional<DailyPlan::Slot> first = std::nullopt);
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  struct Box {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool has(int x, int y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }
  };

  void openStep(const DailyPlan::Step& step);
  void onStepClosed(DailyPlan::Slot slot, bool openedApp);
  const DailyPlan::Step* nextStep() const;  // first open step, nullptr when all are done
  int primaryTop() const;
  void primary();

  const std::string bookPath;
  const std::optional<DailyPlan::Slot> first;
  std::vector<DailyPlan::Step> steps;
  DailyPlan::Slot last = DailyPlan::Slot::Chinese;  // step that was just finished
  int cardsBefore = 0;                              // answered before this sitting
  unsigned long openedAt = 0;
  int minutes = 0;
  Box primaryBox;
  Box secondaryBox;
};
