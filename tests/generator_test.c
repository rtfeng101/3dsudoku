// Checks the solver, grader and generator on a computer, and times them:
//   cc -O2 -o /tmp/generator_test tests/generator_test.c source/generator.c && /tmp/generator_test

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../source/generator.h"

// true if every row, column and box of the full grid g has each of 1-9 once
static int is_valid_grid(int g[9][9])
{
	for (int i = 0; i < 9; i++) {
		int row = 0, col = 0, box = 0;
		for (int j = 0; j < 9; j++) {
			row |= 1 << g[i][j];
			col |= 1 << g[j][i];
			box |= 1 << g[i / 3 * 3 + j / 3][i % 3 * 3 + j % 3];
		}
		if (row != 0x3FE || col != 0x3FE || box != 0x3FE) return 0;
	}
	return 1;
}

int main(void)
{
	// the puzzle and answer main.c used to hardcode
	int puzzle[9][9] = {
		{5, 3, 0, 0, 7, 0, 0, 0, 0}, {6, 0, 0, 1, 9, 5, 0, 0, 0}, {0, 9, 8, 0, 0, 0, 0, 6, 0},
		{8, 0, 0, 0, 6, 0, 0, 0, 3}, {4, 0, 0, 8, 0, 3, 0, 0, 1}, {7, 0, 0, 0, 2, 0, 0, 0, 6},
		{0, 6, 0, 0, 0, 0, 2, 8, 0}, {0, 0, 0, 4, 1, 9, 0, 0, 5}, {0, 0, 0, 0, 8, 0, 0, 7, 9},
	};
	int answer[9][9] = {
		{5, 3, 4, 6, 7, 8, 9, 1, 2}, {6, 7, 2, 1, 9, 5, 3, 4, 8}, {1, 9, 8, 3, 4, 2, 5, 6, 7},
		{8, 5, 9, 7, 6, 1, 4, 2, 3}, {4, 2, 6, 8, 5, 3, 7, 9, 1}, {7, 1, 3, 9, 2, 4, 8, 5, 6},
		{9, 6, 1, 5, 3, 7, 2, 8, 4}, {2, 8, 7, 4, 1, 9, 6, 3, 5}, {3, 4, 5, 2, 8, 6, 1, 7, 9},
	};
	int before[9][9];
	memcpy(before, puzzle, sizeof before);
	assert(solve(puzzle, 2) == 1);	// one solution...
	assert(grade(puzzle) == 1);	// ...that naked singles alone reach
	assert(memcmp(puzzle, before, sizeof puzzle) == 0);	// both leave the grid unchanged
	assert(solve(puzzle, 1) == 1);
	assert(memcmp(puzzle, answer, sizeof puzzle) == 0);
	assert(grade(answer) == 0);	// nothing left to solve

	// two solutions: the answer with a rectangle of 1s and 3s cleared, which fit either way round.
	// generate() trusts grade() for uniqueness, so grade must never solve this.
	int two[9][9];
	memcpy(two, answer, sizeof two);
	two[3][5] = two[4][5] = two[3][8] = two[4][8] = 0;
	assert(grade(two) == 4);
	assert(solve(two, 2) == 2);

	// an empty grid has many solutions: grade can't start, and solve stops counting at the limit
	int empty[9][9] = {0};
	assert(grade(empty) == 4);
	assert(solve(empty, 2) == 2);

	srand(1);
	const char* names[] = {"Easy", "Medium", "Hard"};
	for (int d = 0; d < 3; d++) {
		double total = 0, worst = 0;
		int clues = 0;
		for (int k = 0; k < 200; k++) {
			int g[9][9], copy[9][9];
			clock_t t0 = clock();
			generate(g, d);
			double ms = (clock() - t0) * 1000.0 / CLOCKS_PER_SEC;
			total += ms;
			if (ms > worst) worst = ms;
			for (int i = 0; i < 81; i++) clues += g[i / 9][i % 9] != 0;

			assert(grade(g) == d + 1);	// needs exactly this difficulty's technique
			memcpy(copy, g, sizeof copy);
			assert(solve(copy, 2) == 1);	// unique
			assert(solve(copy, 1) == 1);
			assert(is_valid_grid(copy));
			for (int i = 0; i < 81; i++) {
				if (g[i / 9][i % 9] != 0) assert(copy[i / 9][i % 9] == g[i / 9][i % 9]);	// keeps the givens
			}
		}
		printf("%-6s avg %.1f clues, avg %.2f ms, worst %.2f ms\n", names[d], clues / 200.0, total / 200, worst);
	}
	printf("all checks passed\n");
	return 0;
}
