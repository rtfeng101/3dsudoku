// generator.c: a sudoku solver, a grader that solves like a person to rate difficulty,
// and a puzzle generator built on both.
// No 3DS code in here, so tests/generator_test.c can run it on a computer.

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "generator.h"

// The digits that fit at (row, col) of g, as a bitmask where bit n means n fits.
static int candidates(int g[9][9], int row, int col)
{
	int boxRow = row / 3 * 3, boxCol = col / 3 * 3;
	int used = 0;
	for (int i = 0; i < 9; i++) {
		used |= (1 << g[row][i]) | (1 << g[i][col]) | (1 << g[boxRow + i / 3][boxCol + i % 3]);
	}
	return ~used & 0x3FE;	// bits 1-9 (bit 0 comes from the empty cells)
}

int solve(int g[9][9], int limit)
{
	// fill the empty cell with the fewest candidates first: far less backtracking than going in order
	int best = -1, bestCount = 10, bestMask = 0;
	for (int i = 0; i < 81 && bestCount > 1; i++) {
		if (g[i / 9][i % 9] != 0) continue;
		int mask = candidates(g, i / 9, i % 9);
		int count = __builtin_popcount(mask);
		if (count < bestCount) {
			best = i;
			bestCount = count;
			bestMask = mask;
		}
	}
	if (best < 0) return 1;	// no empty cell left: g is a solution

	int row = best / 9, col = best % 9;
	int found = 0;
	int start = rand() % 9;	// try the digits from a random one, so generate() gets a new grid each time
	for (int k = 0; k < 9; k++) {
		int n = (start + k) % 9 + 1;
		if ((bestMask & (1 << n)) == 0) continue;
		g[row][col] = n;
		found += solve(g, limit - found);
		if (found >= limit) return found;	// stop here, leaving g filled in
	}
	g[row][col] = 0;
	return found;
}

// The grader works on cells numbered 0-80 (row * 9 + col), grouped into 27 units: 9 rows, 9 columns, 9 boxes.
// cand[i] is cell i's notes, a bitmask where bit n means n could still go there (0 once the cell is filled).

// Cell k (0-8) of unit u. Units 0-8 are the rows, 9-17 the columns, 18-26 the boxes.
static int unit_cell(int u, int k)
{
	if (u < 9) return u * 9 + k;
	if (u < 18) return k * 9 + u - 9;
	int box = u - 18;
	return (box / 3 * 3 + k / 3) * 9 + box % 3 * 3 + k % 3;
}

// The box (0-8) of cell i.
static int box_of(int i)
{
	return i / 27 * 3 + i % 9 / 3;
}

// true if cell i is in unit u
static bool in_unit(int u, int i)
{
	if (u < 9) return i / 9 == u;
	if (u < 18) return i % 9 == u - 9;
	return box_of(i) == u - 18;
}

// Puts n in cell i and crosses n off the notes of every cell in its row, column and box.
static void place(int cells[81], int cand[81], int i, int n)
{
	cells[i] = n;
	cand[i] = 0;
	for (int k = 0; k < 9; k++) {
		cand[unit_cell(i / 9, k)] &= ~(1 << n);
		cand[unit_cell(9 + i % 9, k)] &= ~(1 << n);
		cand[unit_cell(18 + box_of(i), k)] &= ~(1 << n);
	}
}

// Level 1, naked single: a cell with one number left in its notes.
static bool naked_single(int cells[81], int cand[81])
{
	for (int i = 0; i < 81; i++) {
		if (cells[i] == 0 && __builtin_popcount(cand[i]) == 1) {
			place(cells, cand, i, __builtin_ctz(cand[i]));
			return true;
		}
	}
	return false;
}

// Level 2, hidden single: a number with one cell left where it can go in a row, column or box.
static bool hidden_single(int cells[81], int cand[81])
{
	for (int u = 0; u < 27; u++) {
		for (int n = 1; n <= 9; n++) {
			int count = 0, where = 0;
			for (int k = 0; k < 9; k++) {
				if (cand[unit_cell(u, k)] & (1 << n)) {
					count++;
					where = unit_cell(u, k);
				}
			}
			if (count == 1) {
				place(cells, cand, where, n);
				return true;
			}
		}
	}
	return false;
}

// Level 3, locked candidates: if a number's spots in one unit all sit in a second unit (a box and a row or column),
// the number has to go where they overlap, so it comes off the notes of the second unit's other cells.
static bool locked_candidates(int cand[81])
{
	for (int u = 0; u < 27; u++) {
		for (int n = 1; n <= 9; n++) {
			// which rows, columns and boxes n's spots in unit u are in, as bitmasks
			int rows = 0, cols = 0, boxes = 0;
			for (int k = 0; k < 9; k++) {
				int i = unit_cell(u, k);
				if (cand[i] & (1 << n)) {
					rows |= 1 << (i / 9);
					cols |= 1 << (i % 9);
					boxes |= 1 << box_of(i);
				}
			}

			// the second unit: one row or one column for a box, one box for a row or column
			int v = -1;
			if (u >= 18 && __builtin_popcount(rows) == 1) v = __builtin_ctz(rows);
			else if (u >= 18 && __builtin_popcount(cols) == 1) v = 9 + __builtin_ctz(cols);
			else if (u < 18 && __builtin_popcount(boxes) == 1) v = 18 + __builtin_ctz(boxes);
			if (v < 0) continue;

			bool progress = false;
			for (int k = 0; k < 9; k++) {
				int i = unit_cell(v, k);
				if ((cand[i] & (1 << n)) && !in_unit(u, i)) {
					cand[i] &= ~(1 << n);
					progress = true;
				}
			}
			if (progress) return true;
		}
	}
	return false;
}

// Level 3, naked pair: two cells of a unit with the same two numbers left. Those numbers go in those two cells,
// so they come off the notes of the unit's other cells.
static bool naked_pair(int cand[81])
{
	for (int u = 0; u < 27; u++) {
		for (int a = 0; a < 9; a++) {
			int pair = cand[unit_cell(u, a)];
			if (__builtin_popcount(pair) != 2) continue;
			for (int b = a + 1; b < 9; b++) {
				if (cand[unit_cell(u, b)] != pair) continue;
				bool progress = false;
				for (int k = 0; k < 9; k++) {
					int i = unit_cell(u, k);
					if (k != a && k != b && (cand[i] & pair)) {
						cand[i] &= ~pair;
						progress = true;
					}
				}
				if (progress) return true;
			}
		}
	}
	return false;
}

int grade(int g[9][9])
{
	int cells[81], cand[81];
	for (int i = 0; i < 81; i++) {
		cells[i] = g[i / 9][i % 9];
		cand[i] = cells[i] != 0 ? 0 : candidates(g, i / 9, i % 9);
	}

	// one step at a time, always with the easiest technique that makes progress, like a person would
	int hardest = 0;
	for (;;) {
		bool full = true;
		for (int i = 0; i < 81; i++) {
			if (cells[i] == 0) full = false;
		}
		if (full) return hardest;

		int level = 0;
		if (naked_single(cells, cand)) level = 1;
		else if (hidden_single(cells, cand)) level = 2;
		else if (locked_candidates(cand) || naked_pair(cand)) level = 3;
		else return 4;	// stuck: needs a technique past these
		if (level > hardest) hardest = level;
	}
}

void generate(int g[9][9], int difficulty)
{
	int level = difficulty + 1;	// the technique each difficulty needs, as grade() numbers them
	static const int minClues[] = {36, 30, 0};	// keeps Easy and Medium from getting sparse and tedious

	do {
		memset(g, 0, sizeof(int[9][9]));	// g is a pointer in here, so sizeof g would be 4
		solve(g, 1);	// a random full grid

		// every cell once, in a random order (Fisher-Yates shuffle)
		int order[81];
		for (int i = 0; i < 81; i++) order[i] = i;
		for (int i = 80; i > 0; i--) {
			int j = rand() % (i + 1);
			int t = order[i];
			order[i] = order[j];
			order[j] = t;
		}

		// empty each cell unless the puzzle would then need a harder technique than this level's.
		// Solving it by logic also proves there's only one answer, so no separate uniqueness check.
		int left = 81;
		for (int i = 0; i < 81 && left > minClues[difficulty]; i++) {
			int row = order[i] / 9, col = order[i] % 9;
			int n = g[row][col];
			g[row][col] = 0;
			if (grade(g) <= level) {
				left--;
			} else {
				g[row][col] = n;	// put it back
			}
		}
	} while (grade(g) != level);	// easier than this level: start over
}
