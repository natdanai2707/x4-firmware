#include <gtest/gtest.h>

#include "study/DailyPlanCore.h"

using daily_plan::budget;
using daily_plan::State;

namespace {
const srs::Day MONDAY = srs::dayFromDate(2026, 12, 21);
}

TEST(DailyPlan, BacklogStopsNewCards) {
  const auto b = budget(110, 7000, 0, 0);
  EXPECT_EQ(b.reviews, 12);
  EXPECT_EQ(b.fresh, 0);
}

TEST(DailyPlan, NewCardsFillTheRoomLeft) {
  EXPECT_EQ(budget(7, 100, 0, 0).reviews, 7);
  EXPECT_EQ(budget(7, 100, 0, 0).fresh, 5);
  EXPECT_EQ(budget(10, 100, 0, 0).fresh, 2);
  EXPECT_EQ(budget(0, 100, 0, 0).total(), 5);
  EXPECT_EQ(budget(0, 3, 0, 0).total(), 3);
}

TEST(DailyPlan, ResumeKeepsTheStepSize) {
  EXPECT_EQ(budget(106, 7000, 0, 4).total(), 8);
  EXPECT_EQ(budget(3, 100, 5, 9).total(), 3);
  EXPECT_EQ(budget(50, 100, 0, 12).total(), 0);
  // New cards already seen in the app the same day count.
  EXPECT_EQ(budget(2, 100, 10, 0).fresh, 0);
}

TEST(DailyPlan, WeekStartsOnMonday) {
  EXPECT_EQ(daily_plan::weekday(MONDAY), 0);
  EXPECT_EQ(daily_plan::weekday(MONDAY + 6), 6);
  EXPECT_EQ(daily_plan::weekStart(MONDAY + 6), MONDAY);
  EXPECT_EQ(daily_plan::weekStart(MONDAY - 1), MONDAY - 7);
}

TEST(DailyPlan, RollToNewDayClearsStepsAndOldWeeks) {
  State s;
  s.day = MONDAY - 1;
  s.done = 7;
  s.cards = {12, 5, 0};
  s.english = "phrases";
  s.brief = "a.cb";
  s.days = {static_cast<srs::Day>(MONDAY - 1), MONDAY};
  daily_plan::rollTo(s, MONDAY);
  EXPECT_EQ(s.done, 0);
  EXPECT_EQ(s.cards[0], 0);
  EXPECT_TRUE(s.english.empty());
  EXPECT_TRUE(s.brief.empty());
  EXPECT_EQ(s.days, std::vector<srs::Day>{MONDAY});
}

TEST(DailyPlan, SaveAndLoad) {
  State s;
  s.day = MONDAY;
  s.done = 3;
  s.cards = {12, 7, 0};
  s.english = "ielts";
  s.brief = "concept-2026-12-21.cb";
  s.days = {MONDAY, static_cast<srs::Day>(MONDAY + 2)};
  const State r = daily_plan::parse(daily_plan::serialize(s));
  EXPECT_EQ(r.day, s.day);
  EXPECT_TRUE(r.isDone(1));
  EXPECT_FALSE(r.isDone(2));
  EXPECT_EQ(r.cards, s.cards);
  EXPECT_EQ(r.english, s.english);
  EXPECT_EQ(r.brief, s.brief);
  EXPECT_EQ(r.days, s.days);
}

TEST(DailyPlan, ParseIgnoresGarbage) {
  const State s = daily_plan::parse("hello\ndone=255\ncards=99,-4,1,2,3\ndays=,,x,70000\n");
  EXPECT_EQ(s.done, 7);
  EXPECT_EQ(s.cards[0], 12);
  EXPECT_EQ(s.cards[1], 0);
  EXPECT_TRUE(s.days.empty());
}
