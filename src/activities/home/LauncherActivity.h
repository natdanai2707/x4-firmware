#pragma once

#include <optional>
#include <string>
#include <vector>

#include "activities/Activity.h"
#include "study/DailyPlan.h"

// App-style home: this week's days, a Today card with one Start button for the
// daily plan, a Continue reading card and a row of apps. Once the plan is done
// the Today card shrinks to a line and the book takes its place. Device tools
// (Browse Files, Library, File Transfer, Settings) live in a drawer that
// slides in from the right edge; the menu button and Back also open it.
class LauncherActivity final : public Activity {
 public:
  LauncherActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool isHomeActivity() const override { return true; }

 private:
  enum class App : uint8_t { Continue, Compound, Vocab, Phrases, Chinese, Sudoku };
  enum class Tool : uint8_t { Files, Library, Transfer, Settings };
  static constexpr int TILE_COUNT = 5;
  static constexpr int APP_COUNT = TILE_COUNT + 1;  // Continue card + tiles
  static constexpr int TOOL_COUNT = 4;
  static constexpr int START = -1;  // `selected` value of the Start button

  void openApp(App app);
  void openTool(Tool tool);
  void setDrawer(bool open);
  int tileAt(int x, int y) const;  // App index or -1
  int toolAt(int x, int y) const;  // Tool index or -1

  void startPlan(std::optional<DailyPlan::Slot> first = std::nullopt);
  bool planOpen() const;  // some step is not done yet
  int firstFocus() const;
  void moveFocus(int delta);
  void buildToday();

  // Layout, set by render() and used by touch hit tests.
  struct Box {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool has(int x, int y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }
  };
  std::vector<DailyPlan::Step> today;
  DailyPlan::Week week;
  Box startBox;
  std::vector<Box> rowBoxes;
  Box menuBox;
  Box sleepBox;  // Sleep button in the device menu
  Box cardBox;
  Box tileBoxes[TILE_COUNT];
  int drawerLeft() const;

  std::string bookTitle;
  std::string bookPath;
  std::string bookAuthor;
  int bookPercent = -1;  // percent read of the Continue book, -1 unknown
  int selected = 0;      // START, or App index; 0 is the Continue card
  bool drawerOpen = false;
  int drawerSelected = 0;
};
