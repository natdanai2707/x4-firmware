#include "SudokuActivity.h"

#include <Arduino.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <Logging.h>
#include <esp_random.h>

#include <algorithm>
#include <cstring>
#include <string>

#include "MappedInputManager.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace {
constexpr const char* SAVE_DIR = "/.crosspoint";
constexpr const char* SAVE_PATH = "/.crosspoint/sudoku.sav";
constexpr const char* SAVE_TMP = "/.crosspoint/sudoku.sav.tmp";
constexpr char MAGIC[4] = {'S', 'D', 'K', 'U'};
constexpr uint8_t VERSION = 1;
constexpr size_t MAX_HISTORY = 600;  // entries; "Fill notes" alone can add 81

constexpr int PAD = 16;
constexpr int GAP = 8;
constexpr int TOOL_H = 50;
constexpr int KEY_GAP = 8;
constexpr int DIGIT_FONT = NOTOSANS_18_FONT_ID;
constexpr int NOTE_FONT = UI_12_FONT_ID;  // drawn scaled to fit a third of a cell

constexpr const char* TOOL_LABELS[] = {"Notes", "Fill notes", "Undo", "New"};

struct SaveData {
  char magic[4];
  uint8_t version;
  uint8_t level;
  uint8_t solved;
  uint8_t reserved;
  uint32_t seconds;
  uint8_t givens[sudoku::CELLS];
  uint8_t solution[sudoku::CELLS];
  uint8_t values[sudoku::CELLS];
  uint8_t pad;
  uint16_t notes[sudoku::CELLS];
};

void drawCentered(const GfxRenderer& r, const int font, const int x, const int y, const int w, const int h,
                  const char* text, const bool black, const EpdFontFamily::Style style = EpdFontFamily::BOLD) {
  const int tw = r.getTextWidth(font, text, style);
  r.drawText(font, x + (w - tw) / 2, y + (h - r.getLineHeight(font)) / 2, text, black, style);
}
}  // namespace

SudokuActivity::SudokuActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("Sudoku", renderer, mappedInput) {}

void SudokuActivity::onEnter() {
  Activity::onEnter();
  enteredAt = millis();
  history.reserve(64);
  if (!load()) {
    newGame(sudoku::Level::Easy);
  } else if (solved) {
    overlay = Overlay::Solved;
  }
  requestUpdate();
}

void SudokuActivity::onExit() {
  save();
  Activity::onExit();
  history.clear();
  history.shrink_to_fit();
}

void SudokuActivity::prepareForSleep() { save(); }

uint32_t SudokuActivity::elapsedSeconds() const {
  return solved ? savedSeconds : savedSeconds + (millis() - enteredAt) / 1000;
}

// ---- State ----

void SudokuActivity::newGame(const sudoku::Level newLevel) {
  sudoku::generate(newLevel, esp_random(), givens, solution);
  level = newLevel;
  std::memcpy(values, givens, sizeof(values));
  std::memset(notes, 0, sizeof(notes));
  solved = false;
  savedSeconds = 0;
  enteredAt = millis();
  history.clear();
  notesMode = false;
  overlay = Overlay::None;
  selected = 0;
  for (int i = 0; i < sudoku::CELLS; ++i) {
    if (givens[i] == 0) {
      selected = i;
      break;
    }
  }
  save();
}

bool SudokuActivity::load() {
  HalFile file;
  if (!Storage.exists(SAVE_PATH) || !Storage.openFileForRead("SUDOKU", SAVE_PATH, file)) return false;
  SaveData data{};
  const bool ok = file.read(&data, sizeof(data)) == static_cast<int>(sizeof(data));
  file.close();
  if (!ok || std::memcmp(data.magic, MAGIC, sizeof(MAGIC)) != 0 || data.version != VERSION ||
      data.level >= sudoku::LEVEL_COUNT) {
    LOG_ERR("SUDOKU", "Ignoring unreadable save");
    return false;
  }
  level = static_cast<sudoku::Level>(data.level);
  solved = data.solved != 0;
  savedSeconds = data.seconds;
  std::memcpy(givens, data.givens, sizeof(givens));
  std::memcpy(solution, data.solution, sizeof(solution));
  std::memcpy(values, data.values, sizeof(values));
  std::memcpy(notes, data.notes, sizeof(notes));
  selected = 0;
  for (int i = 0; i < sudoku::CELLS; ++i) {
    if (values[i] == 0) {
      selected = i;
      break;
    }
  }
  return true;
}

void SudokuActivity::save() {
  SaveData data{};
  std::memcpy(data.magic, MAGIC, sizeof(MAGIC));
  data.version = VERSION;
  data.level = static_cast<uint8_t>(level);
  data.solved = solved ? 1 : 0;
  data.seconds = elapsedSeconds();
  std::memcpy(data.givens, givens, sizeof(givens));
  std::memcpy(data.solution, solution, sizeof(solution));
  std::memcpy(data.values, values, sizeof(values));
  std::memcpy(data.notes, notes, sizeof(notes));

  Storage.ensureDirectoryExists(SAVE_DIR);
  HalFile file;
  if (!Storage.openFileForWrite("SUDOKU", SAVE_TMP, file)) return;
  const bool ok = file.write(&data, sizeof(data)) == sizeof(data);
  file.close();
  if (!ok || !Storage.replaceFile(SAVE_TMP, SAVE_PATH)) LOG_ERR("SUDOKU", "Save failed");
}

void SudokuActivity::beginMove() { pendingGroup = true; }

void SudokuActivity::remember(const int cell) {
  if (history.size() >= MAX_HISTORY) {
    // Drop the oldest whole move.
    size_t cut = 1;
    while (cut < history.size() && !history[cut].groupStart) ++cut;
    history.erase(history.begin(), history.begin() + static_cast<long>(cut));
  }
  history.push_back({static_cast<uint8_t>(cell), values[cell], notes[cell], pendingGroup});
  pendingGroup = false;
}

void SudokuActivity::enterDigit(const int digit) {
  const int c = selected;
  if (givens[c] != 0) return;
  const uint16_t bit = static_cast<uint16_t>(1u << (digit - 1));
  beginMove();
  if (notesMode) {
    if (values[c] != 0) return;
    remember(c);
    notes[c] ^= bit;
  } else if (values[c] == digit) {
    remember(c);
    values[c] = 0;
  } else {
    remember(c);
    values[c] = static_cast<uint8_t>(digit);
    notes[c] = 0;
    // The digit is no longer a candidate for its row, column and box.
    for (int i = 0; i < sudoku::CELLS; ++i) {
      if ((notes[i] & bit) && sudoku::arePeers(c, i)) {
        remember(i);
        notes[i] &= static_cast<uint16_t>(~bit);
      }
    }
    checkSolved();
  }
  save();
}

void SudokuActivity::erase() {
  const int c = selected;
  if (givens[c] != 0 || (values[c] == 0 && notes[c] == 0)) return;
  beginMove();
  remember(c);
  if (values[c] != 0) {
    values[c] = 0;
  } else {
    notes[c] = 0;
  }
  save();
}

void SudokuActivity::fillNotes() {
  beginMove();
  for (int i = 0; i < sudoku::CELLS; ++i) {
    if (values[i] != 0) continue;
    const uint16_t cand = sudoku::candidates(values, i);
    if (cand == notes[i]) continue;
    remember(i);
    notes[i] = cand;
  }
  save();
}

void SudokuActivity::undo() {
  while (!history.empty()) {
    const UndoEntry e = history.back();
    history.pop_back();
    values[e.cell] = e.value;
    notes[e.cell] = e.notes;
    selected = e.cell;
    if (e.groupStart) break;
  }
  save();
}

void SudokuActivity::checkSolved() {
  if (std::memcmp(values, solution, sizeof(values)) != 0) return;
  savedSeconds = elapsedSeconds();
  solved = true;
  notesMode = false;
  overlay = Overlay::Solved;
}

int SudokuActivity::placedCount(const int digit) const {
  int n = 0;
  for (const uint8_t v : values) n += v == digit ? 1 : 0;
  return n;
}

// ---- Input ----

void SudokuActivity::moveSelection(const int dRow, const int dCol) {
  const int row = (sudoku::rowOf(selected) + dRow + 9) % 9;
  const int col = (sudoku::colOf(selected) + dCol + 9) % 9;
  selected = row * 9 + col;
}

void SudokuActivity::handleTap(const int x, const int y) {
  const Layout l = layout();

  if (overlay == Overlay::NewGame) {
    for (int i = 0; i < sudoku::LEVEL_COUNT; ++i) {
      if (l.panelButtons[i].has(x, y)) return newGame(static_cast<sudoku::Level>(i));
    }
    if (l.panelButtons[3].has(x, y)) overlay = solved ? Overlay::Solved : Overlay::None;
    return;
  }
  if (overlay == Overlay::Solved) {
    if (l.panelButtons[0].has(x, y)) overlay = Overlay::NewGame;
    return;
  }

  const int size = l.cell * 9;
  if (x >= l.gridX && x < l.gridX + size && y >= l.gridY && y < l.gridY + size) {
    selected = ((y - l.gridY) / l.cell) * 9 + (x - l.gridX) / l.cell;
    return;
  }
  for (int i = 0; i < KEY_COUNT; ++i) {
    if (!l.keys[i].has(x, y)) continue;
    if (i == ERASE_KEY) {
      erase();
    } else {
      enterDigit(i + 1);
    }
    return;
  }
  for (int i = 0; i < TOOL_COUNT; ++i) {
    if (!l.tools[i].has(x, y)) continue;
    switch (static_cast<Tool>(i)) {
      case Tool::Notes:
        notesMode = !notesMode;
        break;
      case Tool::FillNotes:
        fillNotes();
        break;
      case Tool::Undo:
        undo();
        break;
      case Tool::NewGame:
        overlay = Overlay::NewGame;
        break;
    }
    return;
  }
}

void SudokuActivity::loop() {
  using B = MappedInputManager::Button;
  if (mappedInput.wasReleased(B::Back)) {
    if (overlay == Overlay::NewGame) {
      {
        RenderLock lock;
        overlay = solved ? Overlay::Solved : Overlay::None;
      }
      return requestUpdate();
    }
    finish();
    return;
  }

  int x = 0;
  int y = 0;
  if (mappedInput.wasScreenTapped(x, y)) {
    {
      RenderLock lock;
      handleTap(x, y);
    }
    return requestUpdate();
  }

  if (overlay != Overlay::None) return;
  int dRow = 0;
  int dCol = 0;
  if (mappedInput.wasReleased(B::Up)) dRow = -1;
  if (mappedInput.wasReleased(B::Down)) dRow = 1;
  if (mappedInput.wasReleased(B::Left)) dCol = -1;
  if (mappedInput.wasReleased(B::Right)) dCol = 1;
  if (dRow != 0 || dCol != 0) {
    {
      RenderLock lock;
      moveSelection(dRow, dCol);
    }
    return requestUpdate();
  }
  if (mappedInput.wasReleased(B::Confirm)) {
    {
      RenderLock lock;
      notesMode = !notesMode;
    }
    requestUpdate();
  }
}

// ---- Drawing ----

SudokuActivity::Layout SudokuActivity::layout() const {
  const auto& m = UITheme::getInstance().getMetrics();
  const int w = renderer.getScreenWidth();
  const int h = renderer.getScreenHeight();
  Layout l;
  const int top = m.topPadding + m.headerHeight + 10;
  const int bottom = h - m.buttonHintsHeight - 10;

  // Grid first, then tools, then a 2x5 keypad that takes the remaining height.
  l.cell = (w - 2 * PAD) / 9;
  const int keyMin = 56;
  const int fixed = TOOL_H + GAP * 2 + KEY_GAP + 2 * keyMin;
  l.cell = std::min(l.cell, (bottom - top - fixed) / 9);
  const int size = l.cell * 9;
  l.gridX = (w - size) / 2;
  l.gridY = top;

  const int left = PAD;
  const int width = w - 2 * PAD;
  int y = top + size + GAP + 4;
  const int toolW = (width - (TOOL_COUNT - 1) * KEY_GAP) / TOOL_COUNT;
  for (int i = 0; i < TOOL_COUNT; ++i) l.tools[i] = {left + i * (toolW + KEY_GAP), y, toolW, TOOL_H};
  y += TOOL_H + GAP;

  const int keyH = std::min(76, (bottom - y - KEY_GAP) / 2);
  const int keyW = (width - 4 * KEY_GAP) / 5;
  for (int i = 0; i < KEY_COUNT; ++i) {
    l.keys[i] = {left + (i % 5) * (keyW + KEY_GAP), y + (i / 5) * (keyH + KEY_GAP), keyW, keyH};
  }

  // New game / Solved panels replace the controls, so the grid stays visible.
  const Box& firstKey = l.tools[0];
  const Box& lastKey = l.keys[KEY_COUNT - 1];
  l.panel = {left, firstKey.y, width, lastKey.y + lastKey.h - firstKey.y};
  const Box& p = l.panel;
  if (overlay == Overlay::Solved) {
    l.panelButtons[0] = {p.x + 20, p.y + p.h - 20 - 60, p.w - 40, 60};
  } else {
    const int levelW = (p.w - 40 - 2 * KEY_GAP) / 3;
    const int levelY = p.y + 56;
    for (int i = 0; i < 3; ++i) l.panelButtons[i] = {p.x + 20 + i * (levelW + KEY_GAP), levelY, levelW, 76};
    l.panelButtons[3] = {p.x + 20, p.y + p.h - 16 - 52, p.w - 40, 52};
  }
  return l;
}

void SudokuActivity::drawCell(const Layout& l, const int cell) const {
  const int x = l.gridX + sudoku::colOf(cell) * l.cell;
  const int y = l.gridY + sudoku::rowOf(cell) * l.cell;
  const int cs = l.cell;
  const bool isSelected = cell == selected && overlay == Overlay::None;
  const uint8_t focus = overlay == Overlay::None ? values[selected] : 0;  // digit to highlight elsewhere
  const uint8_t v = values[cell];

  // Selected: filled when it holds a digit, a heavy frame when it holds notes.
  if (isSelected && v != 0) renderer.fillRect(x + 1, y + 1, cs - 1, cs - 1, true);
  if (isSelected && v == 0) renderer.drawRect(x + 1, y + 1, cs - 1, cs - 1, 3, true);
  const bool ink = !isSelected;

  if (v != 0) {
    if (!isSelected && focus != 0 && v == focus) {
      // Same digit as the selected cell: a ring makes the pattern easy to scan.
      renderer.drawRoundedRect(x + 4, y + 4, cs - 7, cs - 7, 2, 6, true);
    }
    const char text[2] = {static_cast<char>('0' + v), 0};
    const auto style = givens[cell] ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    const int tw = renderer.getTextWidth(DIGIT_FONT, text, style);
    const int th = renderer.getLineHeight(DIGIT_FONT);
    const int tx = x + (cs - tw) / 2;
    const int ty = y + (cs - th) / 2;
    renderer.drawText(DIGIT_FONT, tx, ty, text, ink, style);
    if (!givens[cell] && sudoku::clashes(values, cell)) {
      // A clash in its row, column or box: underline the digit.
      renderer.drawLine(x + cs / 2 - 11, y + cs - 9, x + cs / 2 + 11, y + cs - 9, 3, ink);
    }
    return;
  }

  // Pencil marks in a 3x3 layout: 1 top left ... 9 bottom right.
  const uint16_t n = notes[cell];
  if (n == 0) return;
  const int sub = (cs - 4) / 3;
  const int digitH = sub * 3 / 4;
  int32_t advance = 0;
  int top = 0;
  if (!renderer.getCodepointMetrics(NOTE_FONT, '8', EpdFontFamily::BOLD, advance, top) || top <= 0) return;
  const int scale = digitH * 256 / top;
  for (int d = 0; d < 9; ++d) {
    if (!(n & (1u << d))) continue;
    const int sx = x + 2 + (d % 3) * sub;
    const int sy = y + 2 + (d / 3) * sub;
    const uint32_t cp = static_cast<uint32_t>('1' + d);
    renderer.getCodepointMetrics(NOTE_FONT, cp, EpdFontFamily::BOLD, advance, top);
    const int gw = static_cast<int>(advance * scale / 256) >> 4;  // advance is 12.4 fixed point
    renderer.drawScaledCodepoint(NOTE_FONT, cp, EpdFontFamily::BOLD, sx + (sub - gw) / 2, sy + (sub + digitH) / 2,
                                 scale);
    // The selected cell's digit is also boxed in every note, to spot where it can go.
    if (focus == d + 1) renderer.drawRect(sx, sy, sub, sub, 1, true);
  }
}

void SudokuActivity::drawGrid(const Layout& l) const {
  const int size = l.cell * 9;
  for (int i = 0; i < sudoku::CELLS; ++i) drawCell(l, i);
  for (int i = 0; i <= 9; ++i) {
    const int t = i % 3 == 0 ? 3 : 1;
    const int p = i * l.cell;
    const int off = t == 3 ? -1 : 0;
    renderer.fillRect(l.gridX + p + off, l.gridY - 1, t, size + 3, true);
    renderer.fillRect(l.gridX - 1, l.gridY + p + off, size + 3, t, true);
  }
}

void SudokuActivity::drawControls(const Layout& l) const {
  const int smallH = renderer.getLineHeight(SMALL_FONT_ID);
  for (int i = 0; i < TOOL_COUNT; ++i) {
    const Box& b = l.tools[i];
    const bool on = static_cast<Tool>(i) == Tool::Notes && notesMode;
    if (on) {
      renderer.fillRoundedRect(b.x, b.y, b.w, b.h, 10, Color::Black);
    } else {
      renderer.drawRoundedRect(b.x, b.y, b.w, b.h, 2, 10, true);
    }
    const char* label = TOOL_LABELS[i];
    if (static_cast<Tool>(i) == Tool::Notes && notesMode) label = "Notes ON";
    drawCentered(renderer, UI_10_FONT_ID, b.x, b.y, b.w, b.h, label, !on);
  }

  for (int i = 0; i < KEY_COUNT; ++i) {
    const Box& b = l.keys[i];
    if (i == ERASE_KEY) {
      renderer.drawRect(b.x, b.y, b.w, b.h, 2, true);
      drawCentered(renderer, UI_12_FONT_ID, b.x, b.y, b.w, b.h, "Erase", true);
      continue;
    }
    const int digit = i + 1;
    const int left = 9 - placedCount(digit);
    if (left <= 0) renderer.fillRectDither(b.x, b.y, b.w, b.h, Color::LightGray);
    renderer.drawRect(b.x, b.y, b.w, b.h, 2, true);
    const char text[2] = {static_cast<char>('0' + digit), 0};
    if (notesMode) {
      // Pencil-mark keys: the digit sits where it will appear in the cell.
      const int sub = b.w / 3;
      const int subH = b.h / 3;
      const int sx = b.x + ((digit - 1) % 3) * sub;
      const int sy = b.y + ((digit - 1) / 3) * subH;
      drawCentered(renderer, UI_12_FONT_ID, sx, sy, sub, subH, text, true);
    } else {
      drawCentered(renderer, DIGIT_FONT, b.x, b.y - 4, b.w, b.h, text, true);
      if (left > 0) {
        const std::string count = std::to_string(left);
        renderer.drawText(SMALL_FONT_ID, b.x + b.w - 6 - renderer.getTextWidth(SMALL_FONT_ID, count.c_str()),
                          b.y + b.h - smallH - 3, count.c_str());
      }
    }
  }
}

void SudokuActivity::drawPanel(const Layout& l) const {
  const Box& p = l.panel;
  renderer.fillRect(p.x - 4, p.y - 4, p.w + 8, p.h + 8, false);
  renderer.drawRoundedRect(p.x, p.y, p.w, p.h, 2, 16, true);
  const int bigH = renderer.getLineHeight(NOTOSANS_18_FONT_ID);
  const int bodyH = renderer.getLineHeight(UI_12_FONT_ID);
  const int smallH = renderer.getLineHeight(SMALL_FONT_ID);

  if (overlay == Overlay::Solved) {
    const Box& b = l.panelButtons[0];
    const int textH = bigH + bodyH + 6;
    const int ty = p.y + (b.y - p.y - textH) / 2;
    drawCentered(renderer, NOTOSANS_18_FONT_ID, p.x, ty, p.w, bigH, "Solved!", true);
    const uint32_t sec = savedSeconds;
    char line[48];
    if (sec >= 3600) {
      snprintf(line, sizeof(line), "%s  \xC2\xB7  %u h %02u min", sudoku::levelName(level),
               static_cast<unsigned>(sec / 3600), static_cast<unsigned>((sec / 60) % 60));
    } else {
      snprintf(line, sizeof(line), "%s  \xC2\xB7  %u min %02u s", sudoku::levelName(level),
               static_cast<unsigned>(sec / 60), static_cast<unsigned>(sec % 60));
    }
    drawCentered(renderer, UI_12_FONT_ID, p.x, ty + bigH + 6, p.w, bodyH, line, true, EpdFontFamily::REGULAR);
    renderer.fillRoundedRect(b.x, b.y, b.w, b.h, 12, Color::Black);
    drawCentered(renderer, UI_12_FONT_ID, b.x, b.y, b.w, b.h, "New game", false);
    return;
  }

  renderer.drawText(UI_12_FONT_ID, p.x + 20, p.y + (56 - bodyH) / 2 + 2, "New game", true, EpdFontFamily::BOLD);
  const char* pick = "Pick a level";
  renderer.drawText(SMALL_FONT_ID, p.x + p.w - 20 - renderer.getTextWidth(SMALL_FONT_ID, pick),
                    p.y + (56 - smallH) / 2 + 2, pick);
  constexpr const char* LABELS[3] = {"Easy", "Medium", "Hard"};
  constexpr const char* HINTS[3] = {"40 clues", "32 clues", "~26 clues"};
  for (int i = 0; i < 3; ++i) {
    const Box& b = l.panelButtons[i];
    const bool current = !solved && static_cast<int>(level) == i;
    renderer.drawRoundedRect(b.x, b.y, b.w, b.h, current ? 3 : 2, 12, true);
    const int ty = b.y + (b.h - bodyH - smallH) / 2;
    drawCentered(renderer, UI_12_FONT_ID, b.x, ty, b.w, bodyH, LABELS[i], true);
    drawCentered(renderer, SMALL_FONT_ID, b.x, ty + bodyH, b.w, smallH, current ? "Playing now" : HINTS[i], true,
                 current ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);
  }
  const Box& c = l.panelButtons[3];
  renderer.drawRoundedRect(c.x, c.y, c.w, c.h, 2, 12, true);
  drawCentered(renderer, UI_12_FONT_ID, c.x, c.y, c.w, c.h, solved ? "Back" : "Keep playing", true,
               EpdFontFamily::REGULAR);
}

void SudokuActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& m = UITheme::getInstance().getMetrics();
  const int w = renderer.getScreenWidth();
  GUI.drawHeader(renderer, Rect{0, m.topPadding, w, m.headerHeight}, "Sudoku", sudoku::levelName(level));

  const Layout l = layout();
  drawGrid(l);
  if (overlay == Overlay::None) {
    drawControls(l);
  } else {
    drawPanel(l);
  }

  const auto labels = overlay == Overlay::None ? mappedInput.mapLabels("Back", notesMode ? "Pen" : "Notes", "", "")
                                               : mappedInput.mapLabels("Back", "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
