#pragma once

// Built-in study decks shipped inside the firmware (src/study/EmbeddedDecks.h):
//   ielts    IELTS academic word bank
//   phrases  everyday English phrases by situation
// ensureDecks() writes /study/<name>.tsv when the file is missing or its first
// line (the version header) differs from the built-in one, so a WiFi update
// can ship new cards. Progress files are left alone: decks only grow at the
// end, and progress matches cards by order.
namespace StudySeed {
void ensureDecks();
}
