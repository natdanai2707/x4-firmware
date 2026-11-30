#include "PhrasesActivity.h"

#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>

#include "activities/study/StudySessionActivity.h"
#include "components/UITheme.h"
#include "components/icons/trainIcons.h"
#include "fontIds.h"
#include "study/StudyDeck.h"
#include "study/StudySeed.h"

namespace {
constexpr char DECK_PATH[] = "/study/phrases.tsv";
constexpr size_t MAX_DECK_BYTES = 128 * 1024;
constexpr int PAD = 16;
constexpr int GAP = 10;
constexpr char CUE_SEP[] = " \xC2\xB7 ";  // " · " between situation and meaning

std::string field(const std::string& line, size_t& pos) {
  const size_t tab = line.find('\t', pos);
  std::string out = line.substr(pos, tab == std::string::npos ? std::string::npos : tab - pos);
  pos = tab == std::string::npos ? line.size() : tab + 1;
  return out;
}
}  // namespace

PhrasesActivity::PhrasesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("Phrases", renderer, mappedInput) {}

void PhrasesActivity::onEnter() {
  Activity::onEnter();
  StudySeed::ensureDecks();
  load();
  thaiFont = makeUniqueNoThrow<StudyFont>(renderer, StudyFont::Script::Thai);
  if (thaiFont && !thaiFont->load()) thaiFont.reset();
  refreshSummary();
  requestUpdate();
}

void PhrasesActivity::onExit() {
  Activity::onExit();
  phrases.clear();
  phrases.shrink_to_fit();
  topics.clear();
  lines.clear();
  lines.shrink_to_fit();
  pageStarts.clear();
  thaiFont.reset();
}

void PhrasesActivity::load() {
  phrases.clear();
  topics.clear();
  std::string text;
  if (!Storage.exists(DECK_PATH) || !Storage.readFileToString("PHRASES", DECK_PATH, MAX_DECK_BYTES, text)) {
    loaded = false;
    return;
  }
  size_t start = 0;
  while (start < text.size()) {
    size_t end = text.find('\n', start);
    if (end == std::string::npos) end = text.size();
    std::string line = text.substr(start, end - start);
    start = end + 1;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty()) continue;
    if (line.rfind("## ", 0) == 0) {
      topics.push_back({line.substr(3), phrases.size(), 0});
      continue;
    }
    if (line[0] == '#') continue;
    size_t pos = 0;
    Phrase p;
    p.thai = field(line, pos);
    p.english = field(line, pos);
    p.note = field(line, pos);
    const size_t sep = p.thai.find(CUE_SEP);
    if (sep != std::string::npos) p.thai = p.thai.substr(sep + sizeof(CUE_SEP) - 1);
    if (p.english.empty()) continue;
    if (topics.empty()) topics.push_back({"Phrases", 0, 0});
    phrases.push_back(std::move(p));
    topics.back().count++;
  }
  topics.erase(std::remove_if(topics.begin(), topics.end(), [](const Topic& t) { return t.count == 0; }), topics.end());
  loaded = !phrases.empty();
}

void PhrasesActivity::refreshSummary() {
  StudyDeck::Summary sum;
  if (!StudyDeck::summary("phrases", sum)) {
    practiceText = "Deck missing";
  } else if (sum.reviews == 0 && sum.fresh == 0) {
    practiceText = "All done for today";
  } else if (sum.reviews == 0) {
    practiceText = std::to_string(sum.fresh) + " new phrases";
  } else {
    practiceText = std::to_string(sum.reviews) + " review" + (sum.reviews == 1 ? "" : "s");
    if (sum.fresh > 0) practiceText += ", " + std::to_string(sum.fresh) + " new";
  }
}

int PhrasesActivity::fontFor(const std::string& text, const int latinFont) const {
  if (thaiFont && StudyFont::needsThai(text)) return thaiFont->bodyFontId();
  return latinFont;
}

int PhrasesActivity::bodyTop() const {
  const auto& m = UITheme::getInstance().getMetrics();
  return m.topPadding + m.headerHeight + GAP;
}

int PhrasesActivity::footTop() const {
  const auto& m = UITheme::getInstance().getMetrics();
  return renderer.getScreenHeight() - m.buttonHintsHeight - FOOT_H;
}

int PhrasesActivity::listRowsPerPage() const {
  const int top = bodyTop() + PRACTICE_H + GAP * 2 + renderer.getLineHeight(SMALL_FONT_ID) + 6;
  return std::max(1, (footTop() - GAP - top) / ROW_H);
}

void PhrasesActivity::openTopic(const int index) {
  if (index < 0 || index >= static_cast<int>(topics.size())) return;
  {
    RenderLock lock;
    topic = index;
    page = 0;
    layoutTopic();
  }
  requestUpdate();
}

void PhrasesActivity::startPractice() {
  auto screen = makeUniqueNoThrow<StudySessionActivity>(renderer, mappedInput, "phrases", "Phrases");
  if (!screen) {
    LOG_ERR("PHRASES", "OOM: practice screen");
    return;
  }
  startActivityForResult(std::move(screen), [this](const ActivityResult&) {
    refreshSummary();
    requestUpdate();
  });
}

void PhrasesActivity::layoutTopic() {
  lines.clear();
  pageStarts.clear();
  if (topic < 0) return;
  const auto& t = topics[topic];
  const int width = renderer.getScreenWidth() - 2 * PAD;
  const auto add = [&](const std::string& text, const int latinFont, const uint8_t style, const int gap,
                       const bool rule) {
    if (text.empty()) return;
    const int fontId = fontFor(text, latinFont);
    const uint8_t s = fontId == latinFont ? style : EpdFontFamily::REGULAR;  // Thai font: one face
    bool first = true;
    for (auto& w : renderer.wrappedText(fontId, text.c_str(), width, 8, static_cast<EpdFontFamily::Style>(s))) {
      lines.push_back({fontId, s, first ? gap : 0, first && rule, std::move(w)});
      first = false;
    }
  };
  for (size_t i = 0; i < t.count; ++i) {
    const auto& p = phrases[t.first + i];
    add(p.english, UI_12_FONT_ID, EpdFontFamily::BOLD, i == 0 ? 0 : GAP * 2 + 4, i != 0);
    if (showThai) add(p.thai, UI_12_FONT_ID, EpdFontFamily::REGULAR, 2, false);
    add(p.note, SMALL_FONT_ID, EpdFontFamily::REGULAR, 4, false);
  }
  // Paginate; a phrase is not split across pages when it fits on one.
  const int top = bodyTop();
  const int bottom = footTop() - GAP;
  pageStarts.push_back(0);
  int y = top;
  for (size_t i = 0; i < lines.size(); ++i) {
    const bool pageStart = i == pageStarts.back();
    if (lines[i].rule && !pageStart) {
      // Height of the whole phrase block starting here.
      int block = lines[i].gapBefore;
      for (size_t j = i; j < lines.size() && (j == i || !lines[j].rule); ++j) {
        block += renderer.getLineHeight(lines[j].fontId) + (j == i ? 0 : lines[j].gapBefore);
      }
      if (y + block > bottom && block <= bottom - top) {
        pageStarts.push_back(i);
        y = top + renderer.getLineHeight(lines[i].fontId);
        continue;
      }
    }
    const int h = renderer.getLineHeight(lines[i].fontId) + (pageStart ? 0 : lines[i].gapBefore);
    if (y + h > bottom && !pageStart) {
      pageStarts.push_back(i);
      y = top + renderer.getLineHeight(lines[i].fontId);
      continue;
    }
    y += h;
  }
}

void PhrasesActivity::setPage(const int p) {
  if (topic < 0) {
    const int rows = listRowsPerPage();
    const int count = std::max(1, (static_cast<int>(topics.size()) + rows - 1) / rows);
    if (p < 0 || p >= count || p == listPage) return;
    {
      RenderLock lock;
      listPage = p;
      selected = 1 + p * rows;
    }
    requestUpdate();
    return;
  }
  if (p < 0 || p >= static_cast<int>(pageStarts.size()) || p == page) return;
  {
    RenderLock lock;
    page = p;
  }
  requestUpdate();
}

void PhrasesActivity::moveSelection(const int delta) {
  const int count = static_cast<int>(topics.size()) + 1;
  const int next = selected + delta;
  if (next < 0 || next >= count) return;
  {
    RenderLock lock;
    selected = next;
    if (selected > 0) listPage = (selected - 1) / listRowsPerPage();
  }
  requestUpdate();
}

void PhrasesActivity::loop() {
  using B = MappedInputManager::Button;
  int x = 0;
  int y = 0;
  const bool tapped = mappedInput.wasScreenTapped(x, y);
  const int w = renderer.getScreenWidth();

  if (topic < 0) {
    if (mappedInput.wasReleased(B::Back)) {
      finish();
      return;
    }
    if (!loaded) {
      if (tapped || mappedInput.wasReleased(B::Confirm)) finish();
      return;
    }
    if (mappedInput.wasReleased(B::Down) || mappedInput.wasReleased(B::Right)) return moveSelection(1);
    if (mappedInput.wasReleased(B::Up) || mappedInput.wasReleased(B::Left)) return moveSelection(-1);
    if (mappedInput.wasReleased(B::PageForward)) return setPage(listPage + 1);
    if (mappedInput.wasReleased(B::PageBack)) return setPage(listPage - 1);
    if (mappedInput.wasReleased(B::Confirm)) {
      if (selected == 0) return startPractice();
      return openTopic(selected - 1);
    }
    if (tapped) {
      if (practiceBox.has(x, y)) return startPractice();
      const int rows = listRowsPerPage();
      const auto hit = std::find_if(rowBoxes.begin(), rowBoxes.end(), [x, y](const Box& b) { return b.has(x, y); });
      if (hit != rowBoxes.end()) return openTopic(listPage * rows + static_cast<int>(hit - rowBoxes.begin()));
      if (y >= footTop()) {
        if (x < w / 2) return setPage(listPage - 1);
        return setPage(listPage + 1);
      }
    }
    return;
  }

  // One topic.
  if (mappedInput.wasReleased(B::Back)) {
    {
      RenderLock lock;
      topic = -1;
      lines.clear();
      pageStarts.clear();
    }
    requestUpdate();
    return;
  }
  const auto toggleThai = [this] {
    {
      RenderLock lock;
      const int keep = page;
      showThai = !showThai;
      layoutTopic();
      page = std::min(keep, static_cast<int>(pageStarts.size()) - 1);
    }
    requestUpdate();
  };
  if (mappedInput.wasReleased(B::Confirm)) return toggleThai();
  if (mappedInput.wasReleased(B::Down) || mappedInput.wasReleased(B::Right) ||
      mappedInput.wasReleased(B::PageForward)) {
    return setPage(page + 1);
  }
  if (mappedInput.wasReleased(B::Up) || mappedInput.wasReleased(B::Left) || mappedInput.wasReleased(B::PageBack)) {
    return setPage(page - 1);
  }
  if (tapped) {
    const auto& m = UITheme::getInstance().getMetrics();
    if (y < m.topPadding + m.headerHeight && x > w * 2 / 3) return toggleThai();
    setPage(x >= w / 2 ? page + 1 : page - 1);
  }
}

void PhrasesActivity::renderFooter(const int count) {
  const int w = renderer.getScreenWidth();
  const int current = topic < 0 ? listPage : page;
  const int ft = footTop();
  const int icon = 24;
  renderer.drawLine(0, ft, w - 1, ft, 2, true);
  renderer.drawIcon(TrainChevLIcon, PAD - 4, ft + (FOOT_H - icon) / 2, icon);
  renderer.drawIcon(TrainChevRIcon, w - PAD - icon + 4, ft + (FOOT_H - icon) / 2, icon);
  const std::string pg = std::to_string(current + 1) + " / " + std::to_string(count);
  const int pw = renderer.getTextWidth(SMALL_FONT_ID, pg.c_str(), EpdFontFamily::BOLD);
  const int barX = PAD + icon + 12;
  const int barW = w - 2 * PAD - 2 * icon - 24 - pw - 12;
  const int barY = ft + FOOT_H / 2 - 3;
  renderer.fillRoundedRect(barX, barY, barW, 6, 3, Color::LightGray);
  renderer.fillRoundedRect(barX, barY, std::max(6, barW * (current + 1) / count), 6, 3, Color::Black);
  renderer.drawText(SMALL_FONT_ID, barX + barW + 12, ft + (FOOT_H - renderer.getLineHeight(SMALL_FONT_ID)) / 2,
                    pg.c_str(), true, EpdFontFamily::BOLD);
}

void PhrasesActivity::renderList() {
  const auto& m = UITheme::getInstance().getMetrics();
  const int w = renderer.getScreenWidth();
  const int width = w - 2 * PAD;
  const int smallH = renderer.getLineHeight(SMALL_FONT_ID);
  const int bodyH = renderer.getLineHeight(UI_12_FONT_ID);
  const int bigH = renderer.getLineHeight(NOTOSANS_18_FONT_ID);
  const std::string sub = std::to_string(phrases.size()) + " phrases";
  GUI.drawHeader(renderer, Rect{0, m.topPadding, w, m.headerHeight}, "Phrases", loaded ? sub.c_str() : nullptr);

  int y = bodyTop();
  if (!loaded) {
    renderer.drawText(UI_12_FONT_ID, PAD, y + 20, "No phrases yet.", true, EpdFontFamily::BOLD);
    renderer.drawText(UI_12_FONT_ID, PAD, y + 20 + bodyH, "Check that the SD card is in.");
    return;
  }

  // Practice card: Thai on the front, say it in English.
  const int icon = 24;
  practiceBox = {PAD, y, w - PAD, y + PRACTICE_H};
  if (selected == 0) renderer.drawRoundedRect(PAD - 4, y - 4, width + 8, PRACTICE_H + 8, 3, 18, true);
  renderer.fillRoundedRect(PAD, y, width, PRACTICE_H, 14, Color::Black);
  int ty = y + (PRACTICE_H - smallH - bigH - smallH) / 2;
  renderer.drawText(SMALL_FONT_ID, PAD + 18, ty, "PRACTICE SPEAKING", false, EpdFontFamily::BOLD);
  ty += smallH;
  renderer.drawText(NOTOSANS_18_FONT_ID, PAD + 18, ty, practiceText.c_str(), false, EpdFontFamily::BOLD);
  ty += bigH;
  renderer.drawText(SMALL_FONT_ID, PAD + 18, ty, "See the Thai, say it in English, then check", false);
  // White chevron: a light square behind the black-on-white icon.
  const int cx = w - PAD - 18 - icon;
  const int cy = y + (PRACTICE_H - icon) / 2;
  renderer.fillRoundedRect(cx - 6, cy - 6, icon + 12, icon + 12, 8, Color::White);
  renderer.drawIcon(TrainChevRIcon, cx, cy, icon);
  y += PRACTICE_H + GAP * 2;

  renderer.drawText(SMALL_FONT_ID, PAD, y, "TOPICS", true, EpdFontFamily::BOLD);
  y += smallH + 6;

  const int rows = listRowsPerPage();
  const int pages = std::max(1, (static_cast<int>(topics.size()) + rows - 1) / rows);
  rowBoxes.clear();
  for (int r = 0; r < rows; ++r) {
    const int i = listPage * rows + r;
    if (i >= static_cast<int>(topics.size())) break;
    const auto& t = topics[i];
    const bool sel = selected == i + 1;
    if (r > 0) renderer.drawLine(PAD + 4, y, w - PAD - 4, y, true);
    if (sel) renderer.drawRoundedRect(PAD, y + 4, width, ROW_H - 8, 3, 12, true);
    const std::string count = std::to_string(t.count);
    const int countW = renderer.getTextWidth(SMALL_FONT_ID, count.c_str(), EpdFontFamily::BOLD);
    const int nameW = width - 28 - icon - countW - 16;
    renderer.drawText(UI_12_FONT_ID, PAD + 14, y + (ROW_H - bodyH) / 2,
                      renderer.truncatedText(UI_12_FONT_ID, t.name.c_str(), nameW, EpdFontFamily::BOLD).c_str(), true,
                      EpdFontFamily::BOLD);
    renderer.drawText(SMALL_FONT_ID, w - PAD - 12 - icon - 8 - countW, y + (ROW_H - smallH) / 2, count.c_str(), true,
                      EpdFontFamily::BOLD);
    renderer.drawIcon(TrainChevRIcon, w - PAD - 10 - icon, y + (ROW_H - icon) / 2, icon);
    rowBoxes.push_back({PAD, y, w - PAD, y + ROW_H});
    y += ROW_H;
  }
  if (pages > 1) renderFooter(pages);
}

void PhrasesActivity::renderTopic() {
  const auto& m = UITheme::getInstance().getMetrics();
  const int w = renderer.getScreenWidth();
  const auto& t = topics[topic];
  // No subtitle: the Thai button sits on the right; the footer shows pages.
  GUI.drawHeader(renderer, Rect{0, m.topPadding, w, m.headerHeight}, t.name.c_str(), nullptr);

  // Thai on or off, top right: filled when on (same as Compound).
  const char* th = "Thai";
  const int bw = renderer.getTextWidth(UI_12_FONT_ID, th, EpdFontFamily::BOLD) + 28;
  const int bh = 40;
  const int bx = w - PAD - bw;
  const int by = m.topPadding + (m.headerHeight - bh) / 2 + 6;
  if (showThai) {
    renderer.fillRoundedRect(bx, by, bw, bh, 10, Color::Black);
  } else {
    renderer.fillRect(bx, by, bw, bh, false);
    renderer.drawRoundedRect(bx, by, bw, bh, 2, 10, true);
  }
  renderer.drawText(UI_12_FONT_ID, bx + 14, by + (bh - renderer.getLineHeight(UI_12_FONT_ID)) / 2, th, !showThai,
                    EpdFontFamily::BOLD);

  const size_t from = pageStarts.empty() ? 0 : pageStarts[page];
  const size_t to = page + 1 < static_cast<int>(pageStarts.size()) ? pageStarts[page + 1] : lines.size();
  int y = bodyTop();
  for (size_t i = from; i < to; ++i) {
    const auto& l = lines[i];
    if (i != from) y += l.gapBefore;
    if (l.rule && i != from) renderer.drawLine(PAD, y - GAP - 2, w - PAD - 1, y - GAP - 2, true);
    renderer.drawText(l.fontId, PAD, y, l.text.c_str(), true, static_cast<EpdFontFamily::Style>(l.style));
    y += renderer.getLineHeight(l.fontId);
  }
  renderFooter(std::max<int>(1, pageStarts.size()));
}

void PhrasesActivity::render(RenderLock&&) {
  renderer.clearScreen();
  if (topic < 0) {
    renderList();
    const auto labels = mappedInput.mapLabels(tr(STR_BACK), loaded ? "Open" : "OK", "Up", "Down");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  } else {
    renderTopic();
    const auto labels = mappedInput.mapLabels(tr(STR_BACK), showThai ? "Hide Thai" : "Show Thai", "Prev", "Next");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  }
  renderer.displayBuffer();
}
