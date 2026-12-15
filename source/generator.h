// The sudoku solver, grader and puzzle generator. Grids are int[9][9] with 0 for an empty cell.

// Fills in the empty cells of g, counting solutions until it reaches `limit`. At `limit` it stops and leaves g
// holding the last solution; with fewer, g comes back unchanged. solve(g, 1) solves g; solve(copy, 2) == 1 means unique.
int solve(int g[9][9], int limit);

// The hardest technique a person needs to solve g, trying easier ones first: 1 naked singles, 2 hidden singles,
// 3 locked candidates or naked pairs, 4 something past those (or g has more than one solution).
// 0 if g is already full. g comes back unchanged.
int grade(int g[9][9]);

// Fills g with a new puzzle with one solution that grades exactly difficulty + 1: Easy (0) needs naked singles,
// Medium (1) hidden singles, Hard (2) locked candidates or naked pairs.
void generate(int g[9][9], int difficulty);
