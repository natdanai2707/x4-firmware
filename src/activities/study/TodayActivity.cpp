#include "TodayActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>

#include "activities/ActivityManager.h"
#include "activities/study/CompoundActivity.h"
#include "activities/study/CompoundBriefActivity.h"
#include "activities/study/StudySessionActivity.h"
#include "components/PlanUi.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace {
constexpr int PAD = 24;
constexpr int PRIMARY_H = 64;
constexpr int SECONDARY_H = 56;
constexpr int BUTTON_GAP = 12;
}  // namespace

TodayActivity::TodayActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string bookPath,
                             const std::optional<DailyPlan::Slot> first)
    : Activity("Today", renderer, mappedInput), bookPath(std::move(bookPath)), first(first) {}

const DailyPlan::Step* TodayActivity::nextStep() const {
  const auto it = std::find_if(steps.begin(), steps.end(), [](const DailyPlan::Step& s) { return !s.done; });
  return it == steps.end() ? nullptr : &*it;
}

void TodayActivity::onEnter() {
  Activity::onEnter();
  steps = DailyPlan::build();
  const DailyPlan::Step* step = nextStep();
  if (first) {
    const auto it = std::find_if(steps.begin(), steps.end(),
                                 [this](const DailyPlan::Step& s) { return s.slot == *first && !s.done; });
    if (it != steps.end()) step = &*it;
  }
  if (step) {
    openStep(*step);
  } else {
    requestUpdate();  // nothing left: the summary
  }
}

void TodayActivity::openStep(const DailyPlan::Step& step) {
  const DailyPlan::Slot slot = step.slot;
  std::unique_ptr<Activity> screen;
  if (slot != DailyPlan::Slot::Compound) {
    screen = makeUniqueNoThrow<StudySessionActivity>(renderer, mappedInput, step.deck, step.title, slot);
  } else if (!step.brief.empty()) {
    screen = makeUniqueNoThrow<CompoundBriefActivity>(renderer, mappedInput, step.brief, true);
  } else {
    screen = makeUniqueNoThrow<CompoundActivity>(renderer, mappedInput, true);
  }
  if (!screen) {
    LOG_ERR("TODAY", "OOM: step screen");
    finish();
    return;
  }
  cardsBefore = slot == DailyPlan::Slot::Compound ? 0 : DailyPlan::cardsAnswered(slot);
  openedAt = millis();
  const bool openedApp = slot == DailyPlan::Slot::Compound && step.brief.empty();
  startActivityForResult(std::move(screen),
                         [this, slot, openedApp](const ActivityResult&) { onStepClosed(slot, openedApp); });
}

void TodayActivity::onStepClosed(const DailyPlan::Slot slot, const bool openedApp) {
  auto fresh = DailyPlan::build();
  const bool done =
      std::any_of(fresh.begin(), fresh.end(), [slot](const DailyPlan::Step& s) { return s.slot == slot && s.done; });
  {
    RenderLock lock(*this);
    steps = std::move(fresh);
    last = slot;
    minutes = std::max(1, static_cast<int>((millis() - openedAt + 30000UL) / 60000UL));
  }
  if (!done) {
    // Compound has just synced: go on to the brief. Otherwise the step was left
    // midway: back to Home.
    const auto it =
        std::find_if(steps.begin(), steps.end(), [slot](const DailyPlan::Step& s) { return s.slot == slot; });
    if (openedApp && it != steps.end() && !it->brief.empty()) {
      openStep(*it);
    } else {
      finish();
    }
    return;
  }
  requestUpdate();
}

int TodayActivity::primaryTop() const {
  const auto& m = UITheme::getInstance().getMetrics();
  return renderer.getScreenHeight() - m.buttonHintsHeight - 16 - SECONDARY_H - BUTTON_GAP - PRIMARY_H;
}

void TodayActivity::primary() {
  if (const auto* step = nextStep()) {
    openStep(*step);
  } else if (!bookPath.empty()) {
    activityManager.goToReader(bookPath);
  } else {
    finish();
  }
}

void TodayActivity::loop() {
  using B = MappedInputManager::Button;
  if (mappedInput.wasReleased(B::Back)) {
    finish();
    return;
  }
  if (mappedInput.wasReleased(B::Confirm)) return primary();
  int x = 0;
  int y = 0;
  if (mappedInput.wasScreenTapped(x, y)) {
    if (primaryBox.has(x, y)) return primary();
    if (secondaryBox.has(x, y)) finish();
  }
}

void TodayActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& m = UITheme::getInstance().getMetrics();
  const int w = renderer.getScreenWidth();
  const int width = w - 2 * PAD;
  const int smallH = renderer.getLineHeight(SMALL_FONT_ID);
  const int bodyH = renderer.getLineHeight(UI_12_FONT_ID);
  const int bigH = renderer.getLineHeight(NOTOSANS_18_FONT_ID);
  const auto* next = nextStep();

  // One segment per step.
  int y = m.topPadding + 24;
  const int count = std::max<int>(1, steps.size());
  const int doneCount =
      static_cast<int>(std::count_if(steps.begin(), steps.end(), [](const DailyPlan::Step& s) { return s.done; }));
  const int segW = (width - (count - 1) * 8) / count;
  for (int i = 0; i < count; ++i) {
    const int x = PAD + i * (segW + 8);
    if (i < doneCount) {
      renderer.fillRoundedRect(x, y, segW, 12, 6, Color::Black);
    } else {
      renderer.drawRoundedRect(x, y, segW, 12, 2, 6, true);
    }
  }
  y += 12 + (next ? 44 : 32);

  plan_ui::drawCheck(renderer, PAD, y, 72);
  y += 72 + 16;
  const auto lastStep =
      std::find_if(steps.begin(), steps.end(), [this](const DailyPlan::Step& s) { return s.slot == last; });
  const std::string heading = next && lastStep != steps.end() ? lastStep->title + " done" : "Done for today";
  renderer.drawText(NOTOSANS_18_FONT_ID, PAD, y, heading.c_str(), true, EpdFontFamily::BOLD);
  y += bigH + 6;

  if (next) {
    std::string line;
    const int cards = last == DailyPlan::Slot::Compound ? 0 : DailyPlan::cardsAnswered(last) - cardsBefore;
    const std::string took = std::to_string(minutes) + (minutes == 1 ? " minute" : " minutes");
    if (cards > 0) {
      line = std::to_string(cards) + (cards == 1 ? " card in " : " cards in ") + took + ".";
    } else if (lastStep != steps.end()) {
      line = lastStep->text + ".";
    }
    renderer.drawText(UI_12_FONT_ID, PAD, y, renderer.truncatedText(UI_12_FONT_ID, line.c_str(), width).c_str());
    y += bodyH + 36;
    renderer.drawLine(PAD, y, w - PAD - 1, y, 2, true);
    y += 20;
    constexpr int BOX = 80;
    renderer.drawRoundedRect(PAD, y, BOX, BOX, 2, 18, true);
    plan_ui::drawPixelIcon(renderer, plan_ui::iconFor(*next), PAD + (BOX - 48) / 2, y + (BOX - 48) / 2, 3);
    const int tx = PAD + BOX + 18;
    const int tw = w - PAD - tx;
    int ty = y + (BOX - 2 * smallH - bodyH) / 2;
    renderer.drawText(SMALL_FONT_ID, tx, ty, "NEXT", true, EpdFontFamily::BOLD);
    ty += smallH;
    renderer.drawText(UI_12_FONT_ID, tx, ty, next->title.c_str(), true, EpdFontFamily::BOLD);
    ty += bodyH;
    renderer.drawText(SMALL_FONT_ID, tx, ty, renderer.truncatedText(SMALL_FONT_ID, next->text.c_str(), tw).c_str());
  } else {
    const auto week = DailyPlan::week();
    const int left = daily_plan::WEEK_GOAL - week.count;
    std::string line = "All steps finished.";
    if (week.known) {
      line = left <= 0 ? "Weekly goal reached."
                       : std::to_string(left) + (left == 1 ? " more day" : " more days") + " to this week's goal.";
    }
    renderer.drawText(UI_12_FONT_ID, PAD, y, line.c_str());
    y += bodyH + 20;
    for (const auto& s : steps) {
      plan_ui::drawStep(renderer, s, PAD, y, width);
      y += plan_ui::STEP_H;
    }
    renderer.drawLine(PAD, y, w - PAD - 1, y);
    y += 18;
    if (week.known) plan_ui::drawWeek(renderer, week, PAD, y, width);
  }

  const char* primaryLabel = next ? "Continue" : !bookPath.empty() ? "Read your book" : "Back to Home";
  const char* secondaryLabel = next ? "Stop here for now" : "Back to Home";
  const int top = primaryTop();
  primaryBox = {PAD, top, w - PAD, top + PRIMARY_H};
  plan_ui::drawButton(renderer, PAD, top, width, PRIMARY_H, primaryLabel, true);
  secondaryBox = {};
  if (next || !bookPath.empty()) {
    const int sy = top + PRIMARY_H + BUTTON_GAP;
    secondaryBox = {PAD, sy, w - PAD, sy + SECONDARY_H};
    plan_ui::drawButton(renderer, PAD, sy, width, SECONDARY_H, secondaryLabel, false);
  }

  const auto labels = mappedInput.mapLabels(tr(STR_BACK), next ? "Continue" : "OK", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
