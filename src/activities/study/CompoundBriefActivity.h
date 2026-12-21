#pragma once

#include <memory>
#include <string>
#include <vector>

#include "activities/Activity.h"
#include "study/CompoundBrief.h"
#include "study/StudyFont.h"

// One Compound brief as a single article, laid out like the phone app's
// reader: title, market snapshot or core idea, sections, key terms and
// follow-up questions. Each paragraph is followed by its Thai translation;
// Confirm or the Thai button in the header hides it. Down/Right/Next turn pages,
// Up/Left go back. Touch: right half next page, left half previous page.
class CompoundBriefActivity final : public Activity {
 public:
  CompoundBriefActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string path,
                        bool planStep = false);
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  enum class Kind : uint8_t { Text, Metrics };
  struct Line {
    Kind kind;
    int fontId;
    uint8_t style;  // EpdFontFamily style
    int indent;
    int gapBefore;
    bool rule;   // thin line above
    bool bar;    // accent bar on the left, for core idea, impact and examples
    int height;  // Metrics rows only
    int metric;  // first metric index of a Metrics row
    std::string text;
  };

  void layout();
  void addText(const std::string& text, int fontId, uint8_t style, int indent = 0, int gapBefore = 0, bool rule = false,
               bool bar = false);
  int fontFor(const std::string& text, int latinFont) const;
  void setPage(int p);
  int bodyTop() const;
  int bodyBottom() const;
  int footTop() const;  // page footer: arrows, progress, page count
  static constexpr int FOOT_H = 56;

  void nextPage();
  void noteProgress();

  const std::string path;
  const bool planStep;  // opened from the daily plan: closes after the last page
  CompoundBrief brief;
  std::unique_ptr<StudyFont> thaiFont;
  std::vector<Line> lines;
  std::vector<size_t> pageStarts;
  int page = 0;
  bool showThai = true;  // Thai under every paragraph unless hidden
  bool loaded = false;
};
