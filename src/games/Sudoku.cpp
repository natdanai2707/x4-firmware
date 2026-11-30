#include "Sudoku.h"

#include <cstring>

namespace sudoku {
namespace {

// Givens kept per level. Removal stops at this count or when no more cells
// can go without breaking uniqueness.
constexpr int TARGET_CLUES[LEVEL_COUNT] = {40, 32, 25};

int popcount9(uint16_t m) {
  int n = 0;
  while (m) {
    m &= static_cast<uint16_t>(m - 1);
    ++n;
  }
  return n;
}

int lowestDigit(const uint16_t m) {
  for (int d = 0; d < 9; ++d) {
    if (m & (1u << d)) return d;
  }
  return -1;
}

// Picks the n-th set bit of m (0-based), as a digit index.
int nthDigit(uint16_t m, int n) {
  for (int d = 0; d < 9; ++d) {
    if (m & (1u << d)) {
      if (n == 0) return d;
      --n;
    }
  }
  return -1;
}

// Depth-first search over empty cells, fewest candidates first. With an Rng
// the digit order is random (used to build full grids). Stops after `limit`
// solutions; when it stops at a solution, `g` holds that solution.
int search(uint8_t g[CELLS], const int limit, Rng* rng) {
  uint16_t rows[9] = {}, cols[9] = {}, boxes[9] = {};
  for (int i = 0; i < CELLS; ++i) {
    if (g[i] == 0) continue;
    const uint16_t bit = static_cast<uint16_t>(1u << (g[i] - 1));
    if ((rows[rowOf(i)] | cols[colOf(i)] | boxes[boxOf(i)]) & bit) return 0;  // invalid input
    rows[rowOf(i)] |= bit;
    cols[colOf(i)] |= bit;
    boxes[boxOf(i)] |= bit;
  }

  uint8_t cellAt[CELLS];
  uint16_t remaining[CELLS];
  int depth = 0;
  int count = 0;

  const auto place = [&](const int cell, const int d) {
    const uint16_t bit = static_cast<uint16_t>(1u << d);
    g[cell] = static_cast<uint8_t>(d + 1);
    rows[rowOf(cell)] |= bit;
    cols[colOf(cell)] |= bit;
    boxes[boxOf(cell)] |= bit;
  };
  const auto unplace = [&](const int cell) {
    const uint16_t bit = static_cast<uint16_t>(~(1u << (g[cell] - 1)));
    rows[rowOf(cell)] &= bit;
    cols[colOf(cell)] &= bit;
    boxes[boxOf(cell)] &= bit;
    g[cell] = 0;
  };

  bool choose = true;  // true: pick the next cell; false: try the next digit
  while (true) {
    if (choose) {
      int best = -1;
      int bestCount = 10;
      uint16_t bestMask = 0;
      for (int i = 0; i < CELLS && bestCount > 1; ++i) {
        if (g[i] != 0) continue;
        const uint16_t m = static_cast<uint16_t>(~(rows[rowOf(i)] | cols[colOf(i)] | boxes[boxOf(i)]) & ALL_DIGITS);
        const int c = popcount9(m);
        if (c < bestCount) {
          best = i;
          bestCount = c;
          bestMask = m;
          if (c == 0) break;
        }
      }
      if (best < 0) {
        if (++count >= limit) return count;  // g holds this solution
      } else if (bestCount > 0) {
        cellAt[depth] = static_cast<uint8_t>(best);
        remaining[depth] = bestMask;
        ++depth;
      }
      choose = false;
    }

    // Try the next digit at the deepest frame, unwinding exhausted frames.
    if (depth == 0) return count;
    const int cell = cellAt[depth - 1];
    if (g[cell] != 0) unplace(cell);
    uint16_t& rem = remaining[depth - 1];
    if (rem == 0) {
      --depth;
      continue;
    }
    const int d = rng ? nthDigit(rem, rng->below(popcount9(rem))) : lowestDigit(rem);
    rem &= static_cast<uint16_t>(~(1u << d));
    place(cell, d);
    choose = true;
  }
}

}  // namespace

const char* levelName(const Level level) {
  switch (level) {
    case Level::Easy:
      return "Easy";
    case Level::Medium:
      return "Medium";
    case Level::Hard:
      return "Hard";
  }
  return "";
}

bool arePeers(const int a, const int b) {
  return a != b && (rowOf(a) == rowOf(b) || colOf(a) == colOf(b) || boxOf(a) == boxOf(b));
}

uint16_t candidates(const uint8_t grid[CELLS], const int cell) {
  uint16_t used = 0;
  for (int i = 0; i < CELLS; ++i) {
    if (grid[i] != 0 && arePeers(cell, i)) used |= static_cast<uint16_t>(1u << (grid[i] - 1));
  }
  return static_cast<uint16_t>(~used & ALL_DIGITS);
}

int countSolutions(const uint8_t grid[CELLS], const int limit) {
  uint8_t g[CELLS];
  std::memcpy(g, grid, CELLS);
  return search(g, limit, nullptr);
}

void randomSolution(uint8_t grid[CELLS], Rng& rng) {
  std::memset(grid, 0, CELLS);
  search(grid, 1, &rng);
}

void generate(const Level level, const uint32_t seed, uint8_t puzzle[CELLS], uint8_t solution[CELLS]) {
  Rng rng(seed);
  randomSolution(solution, rng);
  std::memcpy(puzzle, solution, CELLS);

  // Remove symmetric pairs (cell and its 180-degree mirror) in random order,
  // keeping each removal only while the solution stays unique.
  uint8_t order[41];
  for (int i = 0; i <= 40; ++i) order[i] = static_cast<uint8_t>(i);
  for (int i = 40; i > 0; --i) {
    const int j = rng.below(i + 1);
    const uint8_t t = order[i];
    order[i] = order[j];
    order[j] = t;
  }
  const int target = TARGET_CLUES[static_cast<int>(level)];
  int clues = CELLS;
  for (const uint8_t a : order) {
    const int b = CELLS - 1 - a;
    const int removed = a == b ? 1 : 2;
    if (clues - removed < target) continue;
    const uint8_t va = puzzle[a];
    const uint8_t vb = puzzle[b];
    puzzle[a] = 0;
    puzzle[b] = 0;
    if (countSolutions(puzzle, 2) == 1) {
      clues -= removed;
    } else {
      puzzle[a] = va;
      puzzle[b] = vb;
    }
  }
}

bool clashes(const uint8_t grid[CELLS], const int cell) {
  const uint8_t v = grid[cell];
  if (v == 0) return false;
  for (int i = 0; i < CELLS; ++i) {
    if (grid[i] == v && arePeers(cell, i)) return true;
  }
  return false;
}

}  // namespace sudoku
