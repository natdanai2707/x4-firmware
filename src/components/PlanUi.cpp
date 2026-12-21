#include "PlanUi.h"

#include <GfxRenderer.h>

#include <algorithm>
#include <string>

#include "components/icons/pixelAppIcons.h"
#include "fontIds.h"

namespace plan_ui {

void drawPixelIcon(const GfxRenderer& r, const uint8_t* bitmap, const int x, const int y, const int px) {
  // Samples one bit per 4x4 block, with the same orientation as drawIcon.
  constexpr int ART = 16;
  constexpr int ROW_BYTES = 8;
  for (int row = 0; row < ART; ++row) {
    for (int col = 0; col < ART; ++col) {
      const int bitCol = col * 4;
      const uint8_t byte = bitmap[row * 4 * ROW_BYTES + (bitCol >> 3)];
      if (((byte >> (7 - (bitCol & 7))) & 1) == 0) r.fillRect(x + (ART - 1 - row) * px, y + col * px, px, px);
    }
  }
}

const uint8_t* iconFor(const DailyPlan::Step& step) {
  if (step.slot == DailyPlan::Slot::Chinese) return PixelChineseIcon;
  if (step.slot == DailyPlan::Slot::Compound) return PixelCompoundIcon;
  return step.deck == "phrases" ? PixelPhrasesIcon : PixelVocabIcon;
}

void drawCheck(const GfxRenderer& r, const int x, const int y, const int size) {
  r.fillRoundedRect(x, y, size, size, size / 4, Color::Black);
  const int cx = x + size * 45 / 100;
  const int cy = y + size * 68 / 100;
  const int pen = std::max(3, size / 14);
  r.drawLine(x + size * 28 / 100, y + size * 51 / 100, cx, cy, pen, false);
  r.drawLine(cx, cy, x + size * 73 / 100, y + size * 34 / 100, pen, false);
}

void drawStep(const GfxRenderer& r, const DailyPlan::Step& step, const int x, const int y, const int width) {
  constexpr int BOX = 44;
  const int smallH = r.getLineHeight(SMALL_FONT_ID);
  const int bodyH = r.getLineHeight(UI_12_FONT_ID);
  r.drawLine(x, y, x + width - 1, y);
  const int by = y + (STEP_H - BOX) / 2;
  if (step.done) {
    drawCheck(r, x, by, BOX);
  } else {
    drawPixelIcon(r, iconFor(step), x + (BOX - 32) / 2, by + (BOX - 32) / 2, 2);
  }
  const char* meta = step.done ? "Done" : "5 min";
  const int mw = r.getTextWidth(SMALL_FONT_ID, meta, EpdFontFamily::BOLD);
  r.drawText(SMALL_FONT_ID, x + width - mw, y + (STEP_H - smallH) / 2, meta, true, EpdFontFamily::BOLD);
  const int tx = x + BOX + 14;
  const int tw = x + width - mw - 12 - tx;
  const int ty = y + (STEP_H - bodyH - smallH) / 2;
  r.drawText(UI_12_FONT_ID, tx, ty, step.title.c_str(), true, step.done ? EpdFontFamily::REGULAR : EpdFontFamily::BOLD);
  r.drawText(SMALL_FONT_ID, tx, ty + bodyH, r.truncatedText(SMALL_FONT_ID, step.text.c_str(), tw).c_str());
}

void drawWeek(const GfxRenderer& r, const DailyPlan::Week& week, const int x, const int y, const int width) {
  constexpr const char* DAYS[] = {"M", "T", "W", "T", "F", "S", "S"};
  constexpr int GAP = 6;
  const int smallH = r.getLineHeight(SMALL_FONT_ID);
  const std::string text = week.count > daily_plan::WEEK_GOAL
                               ? std::to_string(week.count) + " days"
                               : std::to_string(week.count) + " of " + std::to_string(daily_plan::WEEK_GOAL) + " days";
  r.drawText(SMALL_FONT_ID, x, y + (WEEK_H - smallH) / 2, text.c_str(), true, EpdFontFamily::BOLD);
  int bx = x + width - 7 * WEEK_H - 6 * GAP;
  for (int i = 0; i < 7; ++i) {
    if (week.days[i]) {
      drawCheck(r, bx, y, WEEK_H);
    } else {
      r.drawRoundedRect(bx, y, WEEK_H, WEEK_H, i == week.today ? 3 : 1, 8, true);
      const int tw = r.getTextWidth(SMALL_FONT_ID, DAYS[i], EpdFontFamily::BOLD);
      r.drawText(SMALL_FONT_ID, bx + (WEEK_H - tw) / 2, y + (WEEK_H - smallH) / 2, DAYS[i], true, EpdFontFamily::BOLD);
    }
    bx += WEEK_H + GAP;
  }
}

void drawButton(const GfxRenderer& r, const int x, const int y, const int width, const int height, const char* label,
                const bool filled) {
  if (filled) {
    r.fillRoundedRect(x, y, width, height, 14, Color::Black);
  } else {
    r.drawRoundedRect(x, y, width, height, 2, 14, true);
  }
  const int tw = r.getTextWidth(UI_12_FONT_ID, label, EpdFontFamily::BOLD);
  r.drawText(UI_12_FONT_ID, x + (width - tw) / 2, y + (height - r.getLineHeight(UI_12_FONT_ID)) / 2, label, !filled,
             EpdFontFamily::BOLD);
}

}  // namespace plan_ui
