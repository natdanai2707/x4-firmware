#include "LauncherActivity.h"

#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <ctime>

#include "MappedInputManager.h"
#include "RecentBooksStore.h"
#include "activities/ActivityManager.h"
#include "activities/games/SudokuActivity.h"
#include "activities/study/CompoundActivity.h"
#include "activities/study/PhrasesActivity.h"
#include "activities/study/StudySessionActivity.h"
#include "activities/study/TodayActivity.h"
#include "components/PlanUi.h"
#include "components/UITheme.h"
#include "components/icons/folder.h"
#include "components/icons/library.h"
#include "components/icons/pixelAppIcons.h"
#include "components/icons/settings2.h"
#include "components/icons/trainIcons.h"
#include "components/icons/transfer.h"
#include "fontIds.h"
#include "util/BookProgress.h"

namespace {
constexpr int PAD = 16;
constexpr int GAP = 12;
constexpr int ICON = 32;  // drawer icons
constexpr int SMALL_ICON = 24;
constexpr int EDGE = 40;  // right-edge band that starts the drawer swipe
constexpr int DRAWER_ROW = 68;
constexpr const char* WEEKDAYS[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
constexpr const char* MONTHS[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

struct Tile {
  const char* label;
  const char* hint;  // device menu only
  const uint8_t* icon;
};
// Indexed by App - 1 (the Continue card is drawn separately).
constexpr Tile TILES[] = {
    {"Compound", nullptr, PixelCompoundIcon}, {"IELTS", nullptr, PixelVocabIcon},
    {"Phrases", nullptr, PixelPhrasesIcon},   {"Chinese", nullptr, PixelChineseIcon},
    {"Sudoku", nullptr, PixelSudokuIcon},
};
constexpr Tile TOOLS[] = {
    {"Browse files", nullptr, FolderIcon},
    {"Library", "Your books", LibraryIcon},
    {"File transfer", "USB or WiFi", TransferIcon},
    {"Settings", nullptr, Settings2Icon},
};

std::string initials(const std::string& title) {
  std::string out;
  bool start = true;
  for (const char c : title) {
    if (c == ' ') {
      start = true;
    } else if (start && isalnum(static_cast<unsigned char>(c)) && out.size() < 2) {
      out += static_cast<char>(toupper(static_cast<unsigned char>(c)));
      start = false;
    } else {
      start = false;
    }
  }
  return out.empty() ? "B" : out;
}

void drawCentered(const GfxRenderer& r, int font, int x, int y, int w, int h, const char* text, bool black,
                  EpdFontFamily::Style style = EpdFontFamily::REGULAR) {
  const int tw = r.getTextWidth(font, text, style);
  r.drawText(font, x + (w - tw) / 2, y + (h - r.getLineHeight(font)) / 2, text, black, style);
}

}  // namespace

LauncherActivity::LauncherActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("Home", renderer, mappedInput) {}

void LauncherActivity::onEnter() {
  Activity::onEnter();
  const auto& books = RECENT_BOOKS.getBooks();
  for (const auto& b : books) {
    if (RecentBooksStore::isMissing(b)) continue;
    bookPath = b.path;
    bookTitle = b.title.empty() ? b.path.substr(b.path.find_last_of('/') + 1) : b.title;
    bookAuthor = b.author;
    break;
  }
  bookPercent = bookPath.empty() ? -1 : loadBookProgress(bookPath);
  buildToday();
  selected = firstFocus();
  requestUpdate();
}

void LauncherActivity::buildToday() {
  today = DailyPlan::build();
  week = DailyPlan::week();
}

bool LauncherActivity::planOpen() const {
  return std::any_of(today.begin(), today.end(), [](const DailyPlan::Step& s) { return !s.done; });
}

int LauncherActivity::firstFocus() const {
  if (planOpen()) return START;
  return bookPath.empty() ? 1 : 0;
}

// Start, the book, then the apps; entries that are not shown are skipped.
void LauncherActivity::moveFocus(const int delta) {
  int next = selected + delta;
  if (next == 0 && bookPath.empty()) next += delta;
  if (next < firstFocus() || next >= APP_COUNT) return;
  {
    RenderLock lock;
    selected = next;
  }
  requestUpdate();
}

void LauncherActivity::startPlan(const std::optional<DailyPlan::Slot> first) {
  auto screen = makeUniqueNoThrow<TodayActivity>(renderer, mappedInput, bookPath, first);
  if (!screen) {
    LOG_ERR("HOME", "OOM: today screen");
    return;
  }
  startActivityForResult(std::move(screen), [this](const ActivityResult&) {
    buildToday();
    selected = firstFocus();
    requestUpdate();
  });
}

int LauncherActivity::drawerLeft() const { return renderer.getScreenWidth() / 4; }

int LauncherActivity::tileAt(const int x, const int y) const {
  if (cardBox.has(x, y)) return 0;
  for (int i = 0; i < TILE_COUNT; ++i) {
    if (tileBoxes[i].has(x, y)) return i + 1;
  }
  return -1;
}

int LauncherActivity::toolAt(const int x, const int y) const {
  const auto& m = UITheme::getInstance().getMetrics();
  const int top = m.topPadding + m.headerHeight + 64;
  if (x < drawerLeft() || y < top) return -1;
  const int row = (y - top) / DRAWER_ROW;
  return row < TOOL_COUNT ? row : -1;
}

void LauncherActivity::setDrawer(const bool open) {
  {
    RenderLock lock;
    drawerOpen = open;
    drawerSelected = 0;
  }
  requestUpdate();
}

void LauncherActivity::openApp(const App app) {
  std::unique_ptr<Activity> screen;
  switch (app) {
    case App::Continue:
      if (!bookPath.empty()) activityManager.goToReader(bookPath);
      return;
    case App::Compound:
      screen = makeUniqueNoThrow<CompoundActivity>(renderer, mappedInput);
      break;
    case App::Vocab:
      screen = makeUniqueNoThrow<StudySessionActivity>(renderer, mappedInput, "ielts", "IELTS");
      break;
    case App::Phrases:
      screen = makeUniqueNoThrow<PhrasesActivity>(renderer, mappedInput);
      break;
    case App::Chinese:
      screen = makeUniqueNoThrow<StudySessionActivity>(renderer, mappedInput, "chinese", "Chinese");
      break;
    case App::Sudoku:
      screen = makeUniqueNoThrow<SudokuActivity>(renderer, mappedInput);
      break;
  }
  if (!screen) {
    LOG_ERR("HOME", "OOM: app screen");
    return;
  }
  // A popped screen gets no onEnter: refresh what the app may have changed.
  startActivityForResult(std::move(screen), [this](const ActivityResult&) {
    bookPercent = bookPath.empty() ? -1 : loadBookProgress(bookPath);
    buildToday();
    if (selected == START && !planOpen()) selected = firstFocus();
    requestUpdate();
  });
}

void LauncherActivity::openTool(const Tool tool) {
  drawerOpen = false;
  switch (tool) {
    case Tool::Files:
      activityManager.goToFileBrowser();
      break;
    case Tool::Library:
      activityManager.goToLibrary();
      break;
    case Tool::Transfer:
      activityManager.goToFileTransfer();
      break;
    case Tool::Settings:
      activityManager.goToSettings();
      break;
  }
}

void LauncherActivity::loop() {
  using B = MappedInputManager::Button;
  const int w = renderer.getScreenWidth();

  int sx = 0;
  int sy = 0;
  const auto swipe = mappedInput.wasSwipe(&sx, &sy);
  if (!drawerOpen && swipe == MappedInputManager::SwipeDir::Left && sx >= w - EDGE) return setDrawer(true);
  if (drawerOpen && swipe == MappedInputManager::SwipeDir::Right) return setDrawer(false);

  if (mappedInput.wasReleased(B::Back)) return setDrawer(!drawerOpen);

  if (drawerOpen) {
    if (mappedInput.wasReleased(B::Down) || mappedInput.wasReleased(B::Right)) {
      {
        RenderLock lock;
        drawerSelected = (drawerSelected + 1) % TOOL_COUNT;
      }
      return requestUpdate();
    }
    if (mappedInput.wasReleased(B::Up) || mappedInput.wasReleased(B::Left)) {
      {
        RenderLock lock;
        drawerSelected = (drawerSelected + TOOL_COUNT - 1) % TOOL_COUNT;
      }
      return requestUpdate();
    }
    if (mappedInput.wasReleased(B::Confirm)) return openTool(static_cast<Tool>(drawerSelected));
    int x = 0;
    int y = 0;
    if (mappedInput.wasScreenTapped(x, y)) {
      if (x < drawerLeft()) return setDrawer(false);
      if (sleepBox.has(x, y)) {
        drawerOpen = false;
        activityManager.requestSleep();
        return;
      }
      const int t = toolAt(x, y);
      if (t >= 0) openTool(static_cast<Tool>(t));
    }
    return;
  }

  if (mappedInput.wasReleased(B::Right)) return moveFocus(1);
  if (mappedInput.wasReleased(B::Left)) return moveFocus(-1);
  if (mappedInput.wasReleased(B::Down) && selected < 1) return moveFocus(1);
  if (mappedInput.wasReleased(B::Up)) return moveFocus(selected >= 1 ? -selected : -1);
  if (mappedInput.wasReleased(B::Confirm)) {
    if (selected == START) return startPlan();
    return openApp(static_cast<App>(selected));
  }

  int x = 0;
  int y = 0;
  if (mappedInput.wasScreenTapped(x, y)) {
    if (menuBox.has(x, y)) return setDrawer(true);
    if (startBox.has(x, y)) return startPlan();
    for (size_t i = 0; i < rowBoxes.size() && i < today.size(); ++i) {
      if (rowBoxes[i].has(x, y) && !today[i].done) return startPlan(today[i].slot);
    }
    const int t = tileAt(x, y);
    if (t > 0 || (t == 0 && !bookPath.empty())) openApp(static_cast<App>(t));
  }
}

void LauncherActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& m = UITheme::getInstance().getMetrics();
  const int w = renderer.getScreenWidth();
  const int h = renderer.getScreenHeight();
  const int width = w - 2 * PAD;
  const int smallH = renderer.getLineHeight(SMALL_FONT_ID);
  const int bodyH = renderer.getLineHeight(UI_12_FONT_ID);
  const int bigH = renderer.getLineHeight(NOTOSANS_18_FONT_ID);

  // Date and time as the header title; battery sits on the right as usual.
  std::string date;
  const time_t now = time(nullptr);
  if (now > 1577836800) {
    struct tm t{};
    localtime_r(&now, &t);
    char buf[24];
    snprintf(buf, sizeof(buf), "%02d:%02d", t.tm_hour, t.tm_min);
    date = std::string(WEEKDAYS[t.tm_wday]) + " " + std::to_string(t.tm_mday) + " " + MONTHS[t.tm_mon] + "   " + buf;
  }
  GUI.drawHeader(renderer, Rect{0, m.topPadding, w, m.headerHeight}, date.empty() ? "Home" : date.c_str(), nullptr,
                 false);

  // This week's days and the menu button.
  int y = m.topPadding + m.headerHeight + 6;
  const int mb = 48;
  menuBox = {w - PAD - mb, y, w - PAD + 4, y + mb};
  renderer.drawRoundedRect(menuBox.x0, menuBox.y0, mb, mb, 2, 12, true);
  renderer.drawIcon(TrainMenuIcon, menuBox.x0 + (mb - SMALL_ICON) / 2, menuBox.y0 + (mb - SMALL_ICON) / 2, SMALL_ICON);
  menuBox.x0 -= 8;
  if (week.known) plan_ui::drawWeek(renderer, week, PAD + 4, y + (mb - plan_ui::WEEK_H) / 2, width - mb - 20);
  y += mb + 12;

  // Today: the steps of the plan and one button, or a line once it is done.
  rowBoxes.clear();
  startBox = {};
  const bool open = planOpen();
  if (open) {
    const int left = static_cast<int>(std::count_if(today.begin(), today.end(), [](const auto& s) { return !s.done; }));
    const bool started = left < static_cast<int>(today.size());
    constexpr int IN = 16;
    constexpr int START_H = 60;
    const int headH = bodyH + 20;
    const int cardH = headH + static_cast<int>(today.size()) * plan_ui::STEP_H + 4 + START_H + IN;
    renderer.drawRoundedRect(PAD, y, width, cardH, selected == START ? 3 : 2, 18, true);
    renderer.drawText(UI_12_FONT_ID, PAD + IN, y + 11, "Today", true, EpdFontFamily::BOLD);
    const std::string remaining = std::to_string(left * 5) + (started ? " min left" : " min");
    renderer.drawText(SMALL_FONT_ID,
                      w - PAD - IN - renderer.getTextWidth(SMALL_FONT_ID, remaining.c_str(), EpdFontFamily::BOLD),
                      y + 11 + bodyH - smallH - 2, remaining.c_str(), true, EpdFontFamily::BOLD);
    int ry = y + headH;
    for (const auto& s : today) {
      plan_ui::drawStep(renderer, s, PAD + IN, ry, width - 2 * IN);
      rowBoxes.push_back({PAD, ry, w - PAD, ry + plan_ui::STEP_H});
      ry += plan_ui::STEP_H;
    }
    ry += 4;
    const auto next = std::find_if(today.begin(), today.end(), [](const auto& s) { return !s.done; });
    const std::string label = started ? "Continue with " + next->title : "Start";
    plan_ui::drawButton(renderer, PAD + IN, ry, width - 2 * IN, START_H, label.c_str(), true);
    startBox = {PAD + IN, ry, w - PAD - IN, ry + START_H};
    y += cardH + GAP;
  } else if (!today.empty()) {
    constexpr int DONE_H = 72;
    renderer.drawRoundedRect(PAD, y, width, DONE_H, 2, 16, true);
    plan_ui::drawCheck(renderer, PAD + 14, y + (DONE_H - 44) / 2, 44);
    renderer.drawText(UI_12_FONT_ID, PAD + 14 + 44 + 14, y + (DONE_H - bodyH) / 2, "Done for today", true,
                      EpdFontFamily::BOLD);
    y += DONE_H + GAP;
  }

  // Continue reading: larger, with a Read button, once the plan is done.
  const bool bigBook = !open && !bookPath.empty();
  const int coverW = bigBook ? 132 : 52;
  const int coverH = bigBook ? 184 : 72;
  constexpr int READ_H = 60;
  const int contH = coverH + 24 + (bigBook ? READ_H + 16 : 0);
  renderer.drawRoundedRect(PAD, y, width, contH, selected == 0 ? 3 : 2, 16, true);
  cardBox = {PAD, y, w - PAD, y + contH};
  const int cx = PAD + 14;
  const int cy = y + (bigBook ? 14 : (contH - coverH) / 2);
  if (bookPath.empty()) {
    renderer.drawRoundedRect(cx, cy, coverW, coverH, 2, 6, true);
    renderer.drawIcon(TrainBookIcon, cx + (coverW - SMALL_ICON) / 2, cy + (coverH - SMALL_ICON) / 2, SMALL_ICON);
  } else {
    renderer.fillRoundedRect(cx, cy, coverW, coverH, 6, Color::Black);
    drawCentered(renderer, bigBook ? NOTOSANS_18_FONT_ID : UI_12_FONT_ID, cx, cy, coverW, coverH,
                 initials(bookTitle).c_str(), false, EpdFontFamily::BOLD);
  }
  const int tx = cx + coverW + 14;
  const int tw = w - PAD - 14 - tx;
  const std::string title = bookPath.empty() ? "No book open yet" : bookTitle;
  const auto titleLines = renderer.wrappedText(UI_12_FONT_ID, title.c_str(), tw, bigBook ? 3 : 1, EpdFontFamily::BOLD);
  const int textH = smallH + 2 + static_cast<int>(titleLines.size()) * bodyH + 2 + smallH + (bookPercent >= 0 ? 10 : 0);
  int ty = bigBook ? cy : y + (contH - textH) / 2;
  renderer.drawText(SMALL_FONT_ID, tx, ty, "CONTINUE READING", true, EpdFontFamily::BOLD);
  ty += smallH + 2;
  for (const auto& line : titleLines) {
    renderer.drawText(UI_12_FONT_ID, tx, ty, line.c_str(), true, EpdFontFamily::BOLD);
    ty += bodyH;
  }
  ty += 2;
  std::string sub = bookPath.empty() ? "Open one from Library" : bookAuthor;
  if (bookPercent >= 0) sub += (sub.empty() ? "" : "  ·  ") + std::to_string(bookPercent) + "%";
  renderer.drawText(SMALL_FONT_ID, tx, ty, renderer.truncatedText(SMALL_FONT_ID, sub.c_str(), tw).c_str());
  if (bookPercent >= 0) {
    // Progress bar under the author.
    const int by = bigBook ? cy + coverH - 6 : ty + smallH + 4;
    renderer.fillRoundedRect(tx, by, tw, 6, 3, Color::LightGray);
    renderer.fillRoundedRect(tx, by, std::max(6, tw * bookPercent / 100), 6, 3, Color::Black);
  }
  if (bigBook) plan_ui::drawButton(renderer, cx, cy + coverH + 14, width - 28, READ_H, "Read", true);
  y += contH + GAP + 6;

  // Apps in one row.
  const int cellW = width / TILE_COUNT;
  constexpr int TILE = 72;
  constexpr int ICON_PX = 3;
  for (int i = 0; i < TILE_COUNT; ++i) {
    const int x = PAD + i * cellW;
    const int bx = x + (cellW - TILE) / 2;
    renderer.drawRoundedRect(bx, y, TILE, TILE, selected == i + 1 ? 4 : 2, 16, true);
    plan_ui::drawPixelIcon(renderer, TILES[i].icon, bx + (TILE - 16 * ICON_PX) / 2, y + (TILE - 16 * ICON_PX) / 2,
                           ICON_PX);
    drawCentered(renderer, SMALL_FONT_ID, x, y + TILE + 4, cellW, smallH, TILES[i].label, true, EpdFontFamily::BOLD);
    tileBoxes[i] = {x, y, x + cellW, y + TILE + 4 + smallH};
  }

  // Device drawer.
  if (drawerOpen) {
    const int left = drawerLeft();
    const int dTop = m.topPadding + m.headerHeight;
    renderer.fillRectDither(0, dTop, left, h - dTop, Color::LightGray);
    renderer.fillRect(left, dTop, w - left, h - dTop, false);
    renderer.fillRect(left, dTop, 3, h - dTop, true);
    renderer.drawText(NOTOSANS_18_FONT_ID, left + 18, dTop + (60 - bigH) / 2, "Menu", true, EpdFontFamily::BOLD);
    renderer.drawLine(left, dTop + 60, w - 1, dTop + 60, 2, true);
    int dy = dTop + 64;
    for (int i = 0; i < TOOL_COUNT; ++i) {
      const bool sel = i == drawerSelected;
      if (sel) renderer.drawRoundedRect(left + 8, dy + 4, w - left - 14, DRAWER_ROW - 8, 3, 10, true);
      renderer.drawIcon(TOOLS[i].icon, left + 18, dy + (DRAWER_ROW - ICON) / 2, ICON);
      const int lx = left + 18 + ICON + 14;
      const int lh = TOOLS[i].hint ? bodyH + smallH : bodyH;
      const int ly = dy + (DRAWER_ROW - lh) / 2;
      renderer.drawText(UI_12_FONT_ID, lx, ly, TOOLS[i].label, true, EpdFontFamily::BOLD);
      if (TOOLS[i].hint) renderer.drawText(SMALL_FONT_ID, lx, ly + bodyH, TOOLS[i].hint);
      renderer.drawIcon(TrainChevRIcon, w - 14 - SMALL_ICON, dy + (DRAWER_ROW - SMALL_ICON) / 2, SMALL_ICON);
      dy += DRAWER_ROW;
      renderer.drawLine(left + 3, dy - 1, w - 1, dy - 1);
    }
    // Sleep without the side button.
    const int sbH = 56;
    const int sbY = h - m.buttonHintsHeight - 52 - 16 - sbH;
    sleepBox = {left + 16, sbY, w - 16, sbY + sbH};
    renderer.drawRoundedRect(left + 16, sbY, w - left - 32, sbH, 2, 12, true);
    const char* sl = "Sleep now";
    renderer.drawText(UI_12_FONT_ID,
                      left + 16 + (w - left - 32 - renderer.getTextWidth(UI_12_FONT_ID, sl, EpdFontFamily::BOLD)) / 2,
                      sbY + (sbH - bodyH) / 2, sl, true, EpdFontFamily::BOLD);
    const std::string ver = std::string("Firmware ") + CROSSPOINT_VERSION;
    renderer.drawLine(left, h - m.buttonHintsHeight - 52, w - 1, h - m.buttonHintsHeight - 52, 2, true);
    renderer.drawText(SMALL_FONT_ID, left + 18, h - m.buttonHintsHeight - 52 + (52 - smallH) / 2, ver.c_str());
  }

  const auto labels = drawerOpen ? mappedInput.mapLabels("Close", "Open", "Up", "Down")
                                 : mappedInput.mapLabels("Menu", selected == START ? "Start" : "Open", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
