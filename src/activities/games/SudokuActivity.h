#pragma once

#include <cstdint>
#include <vector>

#include "activities/Activity.h"
#include "games/Sudoku.h"

// Sudoku with pencil marks. Tap a cell, then a digit. "Notes" switches the
// keypad to pencil marks; "Fill notes" writes every candidate at once. Placing
// a digit clears it from the notes of its row, column and box. The game is
// saved after every move and resumes on the next visit.
class SudokuActivity final : public Activity {
 public:
  SudokuActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  void onEnter() override;
  void onExit() override;
  void prepareForSleep() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  enum class Overlay : uint8_t { None, NewGame, Solved };
  enum class Tool : uint8_t { Notes, FillNotes, Undo, NewGame };
  static constexpr int TOOL_COUNT = 4;
  static constexpr int KEY_COUNT = 10;  // 1..9 and Erase
  static constexpr int ERASE_KEY = 9;

  struct Box {
    int x = 0, y = 0, w = 0, h = 0;
    bool has(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
  };
  struct Layout {
    int gridX = 0, gridY = 0, cell = 0;
    Box tools[TOOL_COUNT];
    Box keys[KEY_COUNT];
    Box panel;
    Box panelButtons[4];  // New game: Easy, Medium, Hard, Cancel. Solved: New game
  };
  Layout layout() const;

  // One cell before a change; `groupStart` marks the first entry of a move.
  struct UndoEntry {
    uint8_t cell;
    uint8_t value;
    uint16_t notes;
    bool groupStart;
  };

  void newGame(sudoku::Level level);
  bool load();
  void save();
  void beginMove();
  void remember(int cell);
  void enterDigit(int digit);
  void erase();
  void fillNotes();
  void undo();
  void checkSolved();
  int placedCount(int digit) const;
  uint32_t elapsedSeconds() const;
  void handleTap(int x, int y);
  void moveSelection(int dRow, int dCol);

  void drawGrid(const Layout& l) const;
  void drawCell(const Layout& l, int cell) const;
  void drawControls(const Layout& l) const;
  void drawPanel(const Layout& l) const;

  // Game state, saved to the SD card.
  sudoku::Level level = sudoku::Level::Easy;
  uint8_t givens[sudoku::CELLS] = {};
  uint8_t solution[sudoku::CELLS] = {};
  uint8_t values[sudoku::CELLS] = {};
  uint16_t notes[sudoku::CELLS] = {};
  bool solved = false;
  uint32_t savedSeconds = 0;  // play time before this visit

  // Session state.
  std::vector<UndoEntry> history;
  bool pendingGroup = false;
  int selected = 0;
  bool notesMode = false;
  Overlay overlay = Overlay::None;
  unsigned long enteredAt = 0;
};
