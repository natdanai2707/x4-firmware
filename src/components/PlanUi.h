#pragma once

#include <cstdint>

#include "study/DailyPlan.h"

class GfxRenderer;

// Drawing shared by Home and the Today screens.
namespace plan_ui {

constexpr int STEP_H = 66;
constexpr int WEEK_H = 32;

// A 64px pixel-art icon at `px` pixels per art pixel (16 art pixels wide).
void drawPixelIcon(const GfxRenderer& r, const uint8_t* bitmap, int x, int y, int px);
const uint8_t* iconFor(const DailyPlan::Step& step);

// White check mark on a black rounded square.
void drawCheck(const GfxRenderer& r, int x, int y, int size);
// One row: icon or check, name, what is left, time.
void drawStep(const GfxRenderer& r, const DailyPlan::Step& step, int x, int y, int width);
// "2 of 4 days" and seven day boxes.
void drawWeek(const GfxRenderer& r, const DailyPlan::Week& week, int x, int y, int width);
void drawButton(const GfxRenderer& r, int x, int y, int width, int height, const char* label, bool filled);

}  // namespace plan_ui
