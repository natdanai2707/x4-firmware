#include "StudySeed.h"

#include <HalStorage.h>
#include <Logging.h>

#include <algorithm>
#include <cstring>
#include <string>

#include "EmbeddedDecks.h"

namespace {
constexpr char STUDY_DIR[] = "/study";
bool checked = false;

std::string firstLine(const char* data, const size_t size) {
  const char* end = static_cast<const char*>(std::memchr(data, '\n', size));
  return std::string(data, end ? static_cast<size_t>(end - data) : size);
}

// First line of a file on the SD card, "" when missing.
std::string fileFirstLine(const std::string& path) {
  HalFile file;
  if (!Storage.exists(path.c_str()) || !Storage.openFileForRead("STUDY", path, file)) return "";
  char buf[256];
  const int got = file.read(buf, sizeof(buf));
  file.close();
  if (got <= 0) return "";
  std::string line = firstLine(buf, static_cast<size_t>(got));
  if (!line.empty() && line.back() == '\r') line.pop_back();
  return line;
}

bool writeDeck(const std::string& path, const char* data, const size_t size) {
  const std::string tmp = path + ".tmp";
  HalFile file;
  if (!Storage.openFileForWrite("STUDY", tmp, file)) return false;
  size_t done = 0;
  bool ok = true;
  while (ok && done < size) {
    const size_t chunk = std::min<size_t>(4096, size - done);
    ok = file.write(data + done, chunk) == chunk;
    done += chunk;
  }
  file.close();
  return ok && Storage.replaceFile(tmp.c_str(), path.c_str());
}

// The old IELTS starter deck (/study/vocab.tsv) began with the same 20 words
// as the built-in IELTS deck. Carry their progress over once.
void migrateStarterProgress() {
  constexpr char OLD_SRS[] = "/study/vocab.srs";
  constexpr char NEW_SRS[] = "/study/ielts.srs";
  constexpr uint32_t STARTER_CARDS = 20;
  constexpr size_t HEADER = 16;  // StudyDeck ProgressHeader
  constexpr size_t STATE = 8;    // srs::CardState
  if (Storage.exists(NEW_SRS) || !Storage.exists(OLD_SRS)) return;
  HalFile in;
  if (!Storage.openFileForRead("STUDY", OLD_SRS, in)) return;
  uint8_t buf[HEADER + STARTER_CARDS * STATE];
  const int got = in.read(buf, sizeof(buf));
  in.close();
  if (got < static_cast<int>(HEADER) || std::memcmp(buf, "SRS1", 4) != 0) return;
  uint32_t stored = 0;
  std::memcpy(&stored, buf + 8, sizeof(stored));
  const uint32_t keep = std::min<uint32_t>({stored, STARTER_CARDS, static_cast<uint32_t>((got - HEADER) / STATE)});
  std::memcpy(buf + 8, &keep, sizeof(keep));
  HalFile out;
  if (!Storage.openFileForWrite("STUDY", NEW_SRS, out)) return;
  const size_t bytes = HEADER + keep * STATE;
  const bool ok = out.write(buf, bytes) == bytes;
  out.close();
  LOG_INF("STUDY", "IELTS: carried over progress of %u starter cards (%s)", static_cast<unsigned>(keep),
          ok ? "ok" : "failed");
}
}  // namespace

namespace StudySeed {
void ensureDecks() {
  if (checked) return;
  checked = true;
  Storage.ensureDirectoryExists(STUDY_DIR);
  for (const auto& deck : embedded_decks::ALL) {
    const std::string path = std::string(STUDY_DIR) + "/" + deck.name + ".tsv";
    const std::string want = firstLine(deck.data, deck.size);
    if (fileFirstLine(path) == want) continue;
    const bool ok = writeDeck(path, deck.data, deck.size);
    LOG_INF("STUDY", "%s: installed built-in deck (%s)", path.c_str(), ok ? "ok" : "failed");
    if (!ok) checked = false;  // try again next time
  }
  migrateStarterProgress();
}
}  // namespace StudySeed
