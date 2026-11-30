#pragma once

#include <cstdint>

// Sudoku puzzle logic: generator, solver and rule checks. No I/O, no heap.
// Cells are indexed 0..80, row-major. A value of 0 means empty. Notes are a
// 9-bit mask per cell, bit d-1 for digit d.
namespace sudoku {

constexpr int CELLS = 81;
constexpr uint16_t ALL_DIGITS = 0x1FF;

enum class Level : uint8_t { Easy, Medium, Hard };
constexpr int LEVEL_COUNT = 3;
const char* levelName(Level level);

inline int rowOf(const int cell) { return cell / 9; }
inline int colOf(const int cell) { return cell % 9; }
inline int boxOf(const int cell) { return (cell / 27) * 3 + (cell % 9) / 3; }
bool arePeers(int a, int b);  // same row, column or box (a != b)

// Small xorshift generator so a puzzle depends only on its seed.
struct Rng {
  uint32_t state;
  explicit Rng(uint32_t seed) : state(seed ? seed : 0x9E3779B9u) {}
  uint32_t next() {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
  }
  int below(int n) { return static_cast<int>(next() % static_cast<uint32_t>(n)); }
};

// Digits that may go in `cell` given the other filled cells.
uint16_t candidates(const uint8_t grid[CELLS], int cell);

// Number of solutions of `grid`, counted up to `limit`. Iterative, so stack
// use stays small on the device.
int countSolutions(const uint8_t grid[CELLS], int limit);

// Fills `grid` with a random complete solution (grid is overwritten).
void randomSolution(uint8_t grid[CELLS], Rng& rng);

// Builds a puzzle with exactly one solution. `puzzle` gets the givens.
void generate(Level level, uint32_t seed, uint8_t puzzle[CELLS], uint8_t solution[CELLS]);

// True when the value in `cell` repeats in its row, column or box.
bool clashes(const uint8_t grid[CELLS], int cell);

}  // namespace sudoku
