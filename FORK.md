# x4-firmware

Surf's personal firmware for the Xteink X4 Pro, forked from
[CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader).

Goal: a daily device for English (books + IELTS/TOEFL vocab), Thai reading,
Chinese flashcards, and the Compound morning brief.

## Base

| Part | Source | Pinned at |
|---|---|---|
| Firmware | crosspoint-reader `master` | `5d73104` (2026-11-06) |
| SDK (submodule) | Free-Ink/freeink-sdk | `fb7e926` |
| Desktop simulator | crosspoint-reader/crosspoint-simulator, vendored in `tools/` | 2026-11-06 + 3 HAL stubs |

Upstream is kept as the `upstream` remote. Pull upstream fixes with
`git fetch upstream && git merge upstream/master`.

## Run the simulator (no device needed)

```bash
git clone --recursive https://github.com/natdanai2707/x4-firmware
cd x4-firmware
pip install platformio
mkdir -p fs_/books        # put .epub files here (maps to /books on the SD card)
```

macOS:

```bash
brew install sdl2
pio run -e simulator_x4_pro_mac -t run_simulator
```

Linux / WSL:

```bash
sudo apt install libsdl2-dev libssl-dev
pio run -e simulator_x4_pro -t run_simulator
```

Controls: mouse = touch and swipe, H = Home key. Arrow keys and Enter for the side buttons.

## Build for the real device

```bash
pio run -e x4pro                  # build
pio run -e x4pro -t upload        # flash over USB-C
```

Before the first flash: back up the stock firmware with
`esptool.py read_flash 0 ALL stock-backup.bin`.

## Roadmap

1. [x] Fork + X4 Pro simulator build
2. [x] App-style Home: Continue reading, app tiles, device menu from the right edge
3. [x] SRS engine shared by IELTS/TOEFL vocab and Chinese flashcards
4. [x] Chinese font for study cards (`/study/font.ttf`)
5. [x] Compound briefs synced over WiFi (feed setup below)
6. [x] Thai: vowel and tone placement, word breaking, Thai on study cards and in Compound

## Study decks

Built-in decks: `data/study/ielts.tsv` (435 IELTS academic words) and
`data/study/phrases.tsv` (161 spoken phrases in 21 situations) are compiled
into the firmware by `python3 tools/study/embed_decks.py` (writes
`src/study/EmbeddedDecks.h`). On Home the firmware writes them to `/study/`
when missing or when the first line (`# ielts v1`) differs, so a WiFi update
ships new cards. Add cards at the end only and bump the version line.
Compound words stay in Compound; they are no longer added to the IELTS deck.
The old `/study/vocab.tsv` is unused; its 20 starter words keep their
progress in `ielts.srs`.

Phrases app: topic list with a Practice card. Practice shows the Thai cue
(`situation · meaning`), you say the English, then check.

Copy decks to the SD card under `/study/`. Starters live in `data/study/`.

| File | Deck |
|---|---|
| `/study/ielts.tsv` | IELTS word bank (built in, written by the firmware) |
| `/study/phrases.tsv` | Everyday English phrases (built in, written by the firmware) |
| `/study/chinese.tsv` | Chinese |
| `/study/font.ttf` | Chinese font for cards (copy `data/study/font.ttf`) |

One card per line, fields separated by TAB. Field 1 is the front; the rest
show on the back (meaning, then example, then Thai). Lines starting with `#`
are comments. Add new cards at the end only: progress in `/study/<deck>.srs`
is matched by card order.

The Chinese deck is Surf's SpoonfedChinese Simplified deck from AnkiDroid
(8,017 sentences; Hanzi, pinyin, English), with the review progress of
Anki's "Card 1" (Chinese to English) in `chinese.srs`. Convert another Anki
export (.apkg or .colpkg) with:
`python3 tools/study/anki_to_deck.py <file> data/study --name chinese --deck <part of name> --fields Hanzi,Pinyin,English`
then rebuild the font with `make_study_font.py` so it covers the new characters.

Each session: due reviews first (max 100), then up to 10 new cards per day.
Grades: Again (see it again this session), Good, Easy. Progress saves after
every answer. Thai fields are hidden until Thai rendering is done.

Chinese text on cards uses `/study/font.ttf`, separate from the reader font,
so English books keep their font. The included file is Noto Sans CJK SC cut
down to the 3,755 most common characters (covers HSK 1-6), about 1.1 MB.
Rebuild it with more characters, or for a new deck:
`python3 tools/study/make_study_font.py NotoSansCJK-Regular.ttc data/study/font.ttf data/study/chinese.tsv`.
It must be TrueType outlines: the firmware font engine has no CFF (.otf) driver.

Scheduler tests: `cmake -S test -B build/test && cmake --build build/test --target SrsSchedulerTest && build/test/srs_scheduler/SrsSchedulerTest`

## SD card setup

Copy from `data/`:

| SD card path | From | For |
|---|---|---|
| `/study/vocab.tsv`, `/study/chinese.tsv`, `/study/chinese.srs` | `data/study/` | Study decks (+ Anki progress) |
| `/study/font.ttf` | `data/study/font.ttf` | Chinese on cards |
| `/study/thai.ttf` | `data/study/thai.ttf` | Thai meanings on cards |
| `/fonts/Sarabun/*.ttf` | `data/fonts/Sarabun/` | Thai + English reader font |
| `/thai/words.dic` | `data/thai/words.dic` | Thai line breaking |

Then Settings > Reader > Font Family > Sarabun. Sarabun has Latin too, so it
works for English books, and it lets the menus and Compound briefs show Thai.

## Thai

- Vowels and tone marks are zero-advance marks placed by `thaiMark::place`
  (`lib/EpdFont/EpdFontData.h`): tone marks stack above upper vowels and
  SARA AM, upper marks move left of the ascender on ป ฝ ฟ ฬ, lower vowels drop
  under ฎ ฏ. Fonts need no GSUB/GPOS for this.
- Line breaks between Thai words come from `lib/Epub/Epub/ThaiSegmenter`
  (maximal matching on `/thai/words.dic`, loaded into PSRAM). Without the file
  Thai still breaks, at character clusters only.
- Justified text stretches real spaces only, not the joins between Thai words.
- Not covered: rotated (landscape) text uses the generic mark placement.

## Home

Home shows the date and time, this week's days, the Today card, a Continue
reading card and one row of apps. The menu button, a swipe in from the right
edge, or Back open the device menu: Browse Files, Library, File Transfer (USB,
WiFi), Settings, and Sleep now. `src/activities/home/LauncherActivity.*`
replaces the list home; `HomeActivity` is no longer used.

### Daily plan

The Today card is one plan of about 15 minutes with a single Start button:

1. Chinese: up to 12 cards.
2. Phrases: up to 12 cards. Once every phrase has been introduced, this step
   becomes IELTS.
3. Compound: one brief, read to its last page. The newest unread idea comes
   first. Without today's brief the step opens Compound, syncs, and goes on to
   the brief. If the feed has nothing new, the step counts as done.

Due reviews come first; new cards (at most 5 a day) only fill the room left
under 12, so a backlog stops new cards. `TodayActivity` runs the steps with a
short screen between them. Tapping a row starts with that step. Leaving midway
keeps the cards already answered. A day with every step done counts for the
week (goal: 4 days). When the plan is done the card shrinks to one line and the
book gets the space. The app tiles still open full sessions (100 reviews, 10
new).

Rules: `src/study/DailyPlanCore.*` (host tests in `test/daily_plan`). State:
`/.crosspoint/today.txt`, written by `src/study/DailyPlan.*` after every card.

## Compound

The Compound app reads briefs natively with tabs: Today (newest markets brief
and idea, then the rest), Markets, Ideas and Words. Unread briefs carry a NEW
label (opened briefs are listed in `read.txt`). In a brief, the Thai button in
the header shows or hides Thai, and the footer has the arrows, a progress bar
and the page count. Left/Right switch tabs,
Up/Down and Next turn pages, taps on the tab bar or the screen halves work too.

Sync downloads `index.txt` and the plain text `.cb` briefs into the hidden
`/.crosspoint/compound/`, so briefs never show up in Library or Browse Files.
Only today and the two days before are kept; older briefs are deleted on open
and on sync. The first time the app opens each day after 07:00 it syncs by
itself when a WiFi network is saved. Words of new briefs are appended to
`/study/vocab.tsv` (IELTS deck), skipping words already in it. An old
`/compound/` folder from earlier builds is removed on first open.

The feed url is built in. `/.crosspoint/compound/feed.txt` can override it:

    url=https://raw.githubusercontent.com/natdanai2707/compound-feed/main/feed/
    token=<GitHub token with read access, for a private feed>

Publishing: the Compound scheduled tasks run `tools/publish.sh` in
[compound-feed](https://github.com/natdanai2707/compound-feed) after each
brief; it writes an EPUB and a `.cb` file per brief. `tools/compound/compound_epub.py`
here is a copy of the feed repo's builder. The feed keeps the newest 30 briefs.

## Local changes vs upstream

- `src/study/`, `src/activities/study/`: Study hub, SRS scheduler, deck store, study fonts, session screen, Compound sync.
- `lib/Utf8/Utf8.h`, `lib/EpdFont/`, `lib/GfxRenderer/GfxRenderer.cpp`: Thai marks.
- `lib/Epub/Epub/ThaiSegmenter.*`, `ThaiDictionaryStore.*`, `ParsedText.cpp`, `Section.cpp` (cache v74): Thai line breaking.
- `src/activities/home/LauncherActivity.*`, `src/components/PlanUi.*`, `ActivityManager.cpp`: app-style Home with the daily plan and a right-edge device menu.
- `lib/LibraryIndex/LibraryBuilder.cpp`: the `study` folder is not scanned for books.
- `platformio.ini`: added `simulator`, `simulator_x4_pro`, `simulator_x4_pro_mac` envs;
  libraries pulled from GitHub instead of the PlatformIO registry.
- `tools/crosspoint-simulator/src/HalDisplay.h`, `HalStorage.h`: stubbed
  `controllerName()`, `sdTotalBytes()`, `sdUsedBytes()` that current firmware calls
  but the simulator did not yet provide.

## Sleep screen

Every sleep mode shows a text-only quote (Eliud Kipchoge on discipline),
white on black, drawn by `SleepActivity::renderQuoteSleepScreen()`. Sleep
images on the card are no longer used.

## Library

Rows of the books opened most recently show the percent read on the right,
with a bold title while the book is in progress. Home's Continue reading card
shows the same percent with a bar.
