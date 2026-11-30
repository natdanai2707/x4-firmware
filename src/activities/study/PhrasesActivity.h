#pragma once

#include <memory>
#include <string>
#include <vector>

#include "activities/Activity.h"
#include "study/StudyFont.h"

// Everyday English phrases by situation (meeting someone, saying goodbye,
// meetings, restaurants...). Built-in deck /study/phrases.tsv:
//   ## Topic                               starts a topic
//   Thai cue <TAB> English <TAB> when to use   one phrase
// The Thai cue reads "situation · meaning"; the list shows the meaning only.
//
// Screens: a topic list with a Practice card on top, and one topic as pages
// of phrases (English, Thai, when to use). Practice runs the same deck as
// spaced-repetition flashcards: the Thai cue on the front, say the English
// out loud, then check.
class PhrasesActivity final : public Activity {
 public:
  PhrasesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  struct Phrase {
    std::string thai;
    std::string english;
    std::string note;
  };
  struct Topic {
    std::string name;
    size_t first = 0;  // index into phrases
    size_t count = 0;
  };
  struct Line {
    int fontId;
    uint8_t style;
    int gapBefore;
    bool rule;
    std::string text;
  };
  struct Box {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool has(int x, int y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }
  };

  void load();
  void openTopic(int index);
  void startPractice();
  void layoutTopic();
  void setPage(int p);
  void moveSelection(int delta);
  void refreshSummary();
  int fontFor(const std::string& text, int latinFont) const;
  int bodyTop() const;
  int footTop() const;
  int listRowsPerPage() const;
  void renderList();
  void renderTopic();
  void renderFooter(int count);

  static constexpr int FOOT_H = 56;
  static constexpr int ROW_H = 60;
  static constexpr int PRACTICE_H = 104;

  std::vector<Phrase> phrases;
  std::vector<Topic> topics;
  std::vector<Line> lines;
  std::vector<size_t> pageStarts;
  std::vector<Box> rowBoxes;
  Box practiceBox;
  std::unique_ptr<StudyFont> thaiFont;
  std::string practiceText;
  int topic = -1;    // open topic, -1 on the topic list
  int selected = 0;  // list: 0 is Practice, then topics
  int listPage = 0;
  int page = 0;  // topic page
  bool showThai = true;
  bool loaded = false;
};
