// sudoku: a sudoku game for the 3DS/2DS.

#include <3ds.h>
#include <citro2d.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <stdbool.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>	// mkdir
#include "generator.h"

// Screen sizes in pixels. (0, 0) is the top-left corner of each screen.
#define TOP_WIDTH     400
#define BOTTOM_WIDTH  320
#define SCREEN_HEIGHT 240	// both screens are the same height

// Bottom screen layout, shared by draw_bottom (drawing) and handle_input (touch hitboxes).
// 3x3 box
#define CELL_SIZE 48
#define BOX_SIZE  (3 * CELL_SIZE)	// 144
#define BOX_X     10	// 8px left margin + 2px border
#define BOX_Y     42	// leaves room above for the settings button and "Box N" label
// number pad
#define KEY_SIZE  44
#define KEY_GAP   8
#define PAD_SIZE  (3 * KEY_SIZE + 2 * KEY_GAP)	// 148, same as the box with its border
#define PAD_X     (BOX_X + BOX_SIZE + 10)	// 164: 8px gap after the border, ends at x=311 (8px right margin)
#define PAD_Y     (BOX_Y + (BOX_SIZE - PAD_SIZE) / 2)	// 40: centered on the box, so it lines up with the border
// Pen | Pencil switch and Erase button
#define TOOL_Y    (BOX_Y + BOX_SIZE + 10)	// 196, 8px gap after the bottom border
#define TOOL_H    36	// ends at y=231 (8px bottom margin)
#define SWITCH_X  (BOX_X - 2)	// 8, lines up with the box's outer border
#define SWITCH_W  (BOX_SIZE + 4)	// 148, the box plus its border
#define HALF_W    (SWITCH_W / 2)	// 74, Pen | Pencil
// ☰ button, back to the home screen (in the game and in History)
#define SET_X     8
#define SET_Y     8
#define SET_SIZE  24	// ends at y=31, 8px above the box border

// Home screen layout, shared by draw_home and handle_home: a column of 5 buttons,
// Continue, Easy, Medium, Hard, History
#define MENU_X    32
#define MENU_Y    14	// (240 - 5 * MENU_H - 4 * MENU_GAP) / 2, centers the column
#define MENU_W    256
#define MENU_H    36
#define MENU_GAP  8

// History screen layout, shared by draw_history and handle_history: a page of rows under the ☰ button
#define ROW_X     8
#define ROW_Y     40	// lines up with the box border in the game
#define ROW_W     304	// 8px margins
#define ROW_H     22
#define ROW_GAP   2
#define ROWS      8	// rows per page, the last ends at y=230

// Colors, shared by both screens. #define because C2D_Color32 isn't a compile-time constant in C.
#define WHITE               C2D_Color32(0xFF, 0xFF, 0xFF, 0xFF)	// screen background
#define CELL_COLOR          C2D_Color32(0xF4, 0xF1, 0xEA, 0xFF)	// cream, so the cells show on the white background
#define THIN_COLOR          C2D_Color32(0xC8, 0xC4, 0xBC, 0xFF)	// light gray, between cells
#define THICK_COLOR         C2D_Color32(0x3A, 0x3A, 0x44, 0xFF)	// dark, around the box
#define HIGHLIGHT_COLOR     C2D_Color32(0xAD, 0xD8, 0xE6, 0xFF)	// pastel blue, highlight
#define BOX_HIGHLIGHT_COLOR C2D_Color32(0xD6, 0xEB, 0xF2, 0xFF)	// HIGHLIGHT_COLOR halfway to white, the cursor's 3x3 box
#define PEN_COLOR           C2D_Color32(0x2B, 0x4C, 0x9E, 0xFF)	// dark blue, player numbers that aren't locked in yet
#define CONFLICT_COLOR      C2D_Color32(0xC8, 0x30, 0x30, 0xFF)	// red, penned numbers that repeat in their row, column or box
#define CONFLICT_BG_COLOR   C2D_Color32(0xF6, 0xD3, 0xD3, 0xFF)	// light red, background of a conflicting cell

// Files on the SD card. Changing what one holds? Rename it too, or old files get misread.
#define SAVE_PATH    "sdmc:/3ds/sudoku/game.bin"	// the unfinished game, for Continue
#define HISTORY_PATH "sdmc:/3ds/sudoku/history.bin"	// one Record per solve, oldest first

// 0 means an empty cell.
int board[9][9];
// true for cells that came with the puzzle or got locked in (the player can't change them).
bool fixed[9][9];
// bitmask per cell where bit n means note n is set
u16 notes[9][9];

int cursorRow = 0, cursorCol = 0;
bool pencil = false;

// The numbers the current puzzle started with, kept for its history record.
int givens[9][9];
// The answer to the current puzzle, from solve(). Used to lock in correct rows, columns and boxes.
int solution[9][9];
int difficulty;	// 0 Easy, 1 Medium, 2 Hard: an index into DIFFICULTY_NAMES
u32 frames;	// frames played in the current game, 60 a second
bool canContinue;	// true while there's an unsolved game for the home screen's Continue button

static const char* const DIFFICULTY_NAMES[] = {"Easy", "Medium", "Hard"};

// Which screen is up. main() picks the input and draw functions by it.
enum { SCREEN_HOME, SCREEN_GAME, SCREEN_HISTORY } screen = SCREEN_HOME;
int homeChoice;	// selected home button: 0 Continue, 1-3 a difficulty, 4 History
int generating = -1;	// difficulty being made. Set on the frame its button is picked, so "Making a puzzle..." shows during the wait

// One solved puzzle in the history file.
typedef struct {
	u8 difficulty;
	int givens[9][9];
	u32 seconds;	// solve time
	time_t date;	// when it was solved
} Record;

// shortcut: History shows only the newest 100 solves, read the file a page at a time if players want them all
#define MAX_HISTORY 100
Record history[MAX_HISTORY];	// newest first, filled by load_history
int historyCount;
int historyChoice;	// selected row, an index into history[]

// Starts a game from a puzzle's given numbers: resets the board, notes, cursor and timer, and solves for solution[][].
void start_game(int puzzle[9][9], int diff)
{
	memcpy(givens, puzzle, sizeof givens);
	memcpy(solution, puzzle, sizeof solution);
	solve(solution, 1);

	for (int row = 0; row < 9; row++) {
		for (int col = 0; col < 9; col++) {
			board[row][col] = puzzle[row][col];
			fixed[row][col] = puzzle[row][col] != 0;	// given numbers can't be changed
		}
	}
	memset(notes, 0, sizeof notes);
	cursorRow = cursorCol = 0;
	pencil = false;
	difficulty = diff;
	frames = 0;
	canContinue = true;
	screen = SCREEN_GAME;
}

// can `num` go at (row, col)? false if it repeats in the row, the column or the 3x3 box (the cell itself doesn't count)
bool is_valid(int row, int col, int num)
{
	int boxRow = row / 3 * 3;
	int boxCol = col / 3 * 3;
	
	for (int i = 0; i < 9; i++) {
		// check row and col cells
		if (i != col && board[row][i] == num) return false;
		if (i != row && board[i][col] == num) return false;
		
		// check the box cells that aren't checked by row and col check
		int r = boxRow + i / 3;
		int c = boxCol + i % 3;
		if ((r != row || c != col) && board[r][c] == num) return false;
	}

	return true;
}

// true for a penned digit that repeats in its row, column or box (empty and fixed cells never conflict)
bool is_conflict(int row, int col)
{
	return board[row][col] != 0 && !fixed[row][col] && !is_valid(row, col, board[row][col]);
}

// true when board matches solution
bool is_solved(void)
{
	return memcmp(board, solution, sizeof board) == 0;	// 0 means the bytes match
}

// true when (px, py) is inside the rect (x, y, w, h), same pixels C2D_DrawRectSolid fills
bool inside(int px, int py, int x, int y, int w, int h)
{
	return px >= x && px < x + w && py >= y && py < y + h;
}

// After a pen entry at (row, col): if its row, column or box matches the solution, lock those 9 cells.
void lock_groups(int row, int col)
{
	int boxRow = row / 3 * 3, boxCol = col / 3 * 3;	// top-left cell of the box
	bool rowOk = true, colOk = true, boxOk = true;

	// check: any cell that differs from solution[][] makes its group not ok
	for (int i = 0; i < 9; i++) {
		// check row
		if (board[row][i] != solution[row][i]) rowOk = false;
		// check col
		if (board[i][col] != solution[i][col]) colOk = false;
		// box: board[boxRow + i / 3][boxCol + i % 3]
		if (board[boxRow + i / 3][boxCol + i % 3] != solution[boxRow + i / 3][boxCol + i % 3]) boxOk = false;
	}

	// lock: set fixed = true for every cell of each ok group
	for (int i = 0; i < 9; i++) {
		if (rowOk) fixed[row][i] = true;
		if (colOk) fixed[i][col] = true;
		if (boxOk) fixed[boxRow + i/3][boxCol + i % 3] = true;
	}
}

// Writes the unfinished game to the SD card, so Continue works after the app closes.
void save_game(void)
{
	FILE* f = fopen(SAVE_PATH, "wb");
	if (!f) return;
	fwrite(givens, sizeof givens, 1, f);
	fwrite(board, sizeof board, 1, f);
	fwrite(fixed, sizeof fixed, 1, f);
	fwrite(notes, sizeof notes, 1, f);
	fwrite(&difficulty, sizeof difficulty, 1, f);
	fwrite(&frames, sizeof frames, 1, f);
	fclose(f);
}

// Reads back what save_game wrote. false if there's no save, or it's cut short or corrupt.
bool load_game(void)
{
	FILE* f = fopen(SAVE_PATH, "rb");
	if (!f) return false;
	bool ok = fread(givens, sizeof givens, 1, f) == 1
		&& fread(board, sizeof board, 1, f) == 1
		&& fread(fixed, sizeof fixed, 1, f) == 1
		&& fread(notes, sizeof notes, 1, f) == 1
		&& fread(&difficulty, sizeof difficulty, 1, f) == 1
		&& fread(&frames, sizeof frames, 1, f) == 1;
	fclose(f);

	memcpy(solution, givens, sizeof solution);
	return ok && difficulty >= 0 && difficulty < 3 && solve(solution, 1) == 1;
}

// Adds the game just solved to the history file, and deletes its save: there's nothing left to continue.
void record_solve(void)
{
	Record r = { .difficulty = difficulty, .seconds = frames / 60, .date = time(NULL) };
	memcpy(r.givens, givens, sizeof r.givens);

	// "r+b" and a seek instead of "ab": a record cut short by a power cut gets written over, not left to shift every later one
	FILE* f = fopen(HISTORY_PATH, "r+b");
	if (!f) f = fopen(HISTORY_PATH, "ab");	// no file yet. Not "wb": that would wipe the history if "r+b" failed some other way
	if (f) {
		fseek(f, 0, SEEK_END);
		fseek(f, ftell(f) / (long)sizeof r * (long)sizeof r, SEEK_SET);
		fwrite(&r, sizeof r, 1, f);
		fclose(f);
	}

	remove(SAVE_PATH);
	canContinue = false;
}

// Reads the newest solves (up to MAX_HISTORY) from the history file into history[], newest first.
void load_history(void)
{
	historyCount = 0;
	FILE* f = fopen(HISTORY_PATH, "rb");
	if (!f) return;	// nothing solved yet

	fseek(f, 0, SEEK_END);
	long total = ftell(f) / (long)sizeof(Record);	// a half-written record at the end doesn't count
	for (long i = total - 1; i >= 0 && historyCount < MAX_HISTORY; i--) {
		Record* r = &history[historyCount];
		fseek(f, i * (long)sizeof(Record), SEEK_SET);
		if (fread(r, sizeof *r, 1, f) == 1 && r->difficulty < 3) {	// a corrupt record would read past DIFFICULTY_NAMES
			historyCount++;
		}
	}
	fclose(f);
}

// Shows the home screen, with Continue picked if there's a game to go back to. Leaving a game saves it,
// so Continue survives a crash too.
void go_home(void)
{
	if (screen == SCREEN_GAME && canContinue) save_game();
	homeChoice = canContinue ? 0 : 1;
	screen = SCREEN_HOME;
}

// Game screen: D-pad moves the cursor, the circle pad jumps a box, the touch screen picks numbers and tools,
// B erases, L/R flip Pen | Pencil, ☰ goes home. kDown = buttons pressed this frame (from hidKeysDown()).
void handle_input(u32 kDown)
{
	// set by steps 2-3: 1-9 from the pad, -1 for erase, 0 if nothing was pressed
	int num = 0;

	// step 1: D-pad moves the cursor around the 9x9 board
	if (kDown & KEY_DUP) {
		cursorRow = (cursorRow + 8) % 9;
	}
	if (kDown & KEY_DDOWN) {
		cursorRow = (cursorRow + 1) % 9;
	}
	if (kDown & KEY_DLEFT) {
		cursorCol = (cursorCol + 8) % 9;
	}
	if (kDown & KEY_DRIGHT) {
		cursorCol = (cursorCol + 1) % 9;
	}

	// circle pad jumps a whole box, keeping the spot inside the box
	if (kDown & KEY_CPAD_UP) {
		cursorRow = (cursorRow + 6) % 9;
	}
	if (kDown & KEY_CPAD_DOWN) {
		cursorRow = (cursorRow + 3) % 9;
	}
	if (kDown & KEY_CPAD_LEFT) {
		cursorCol = (cursorCol + 6) % 9;
	}
	if (kDown & KEY_CPAD_RIGHT) {
		cursorCol = (cursorCol + 3) % 9;
	}

	// step 2: buttons for the tools
	if (kDown & (KEY_L | KEY_R)) {
		pencil = !pencil;
	}
	if (kDown & KEY_B) {
		num = -1;
	}

	// step 3: touch, only on the frame the stylus lands. Each hitbox is the same rect draw_bottom draws.
	if (kDown & KEY_TOUCH) {
		touchPosition touch;
		hidTouchRead(&touch);	// touch.px, touch.py are bottom-screen pixels
		int px = touch.px;
		int py = touch.py;

		// cells of the 3x3 box: select that cell
		int boxRow = cursorRow / 3;
		int boxCol = cursorCol / 3;	// the box on screen, read before the cursor moves
		for (int row = 0; row < 3; row++) {
			for (int col = 0; col < 3; col++) {
				if (inside(px, py, BOX_X + col * CELL_SIZE, BOX_Y + row * CELL_SIZE, CELL_SIZE, CELL_SIZE)) {
					cursorRow = boxRow * 3 + row;
					cursorCol = boxCol * 3 + col;
				}
			}
		}

		// pad keys: enter that number
		for (int row = 0; row < 3; row++) {
			for (int col = 0; col < 3; col++) {
				if (inside(px, py, PAD_X + col * (KEY_SIZE + KEY_GAP), PAD_Y + row * (KEY_SIZE + KEY_GAP), KEY_SIZE, KEY_SIZE)) {
					num = col + 1 + row * 3;
				}
			}
		}

		// Pen half of the switch
		if (inside(px, py, SWITCH_X, TOOL_Y, HALF_W, TOOL_H)) {
			pencil = false;
		}
		// Pencil half of the switch
		if (inside(px, py, SWITCH_X + HALF_W, TOOL_Y, HALF_W, TOOL_H)) {
			pencil = true;
		}

		// Erase button
		if (inside(px, py, PAD_X, TOOL_Y, PAD_SIZE, TOOL_H)) {
			num = -1;
		}

		// ☰ button: back to the home screen
		if (inside(px, py, SET_X, SET_Y, SET_SIZE, SET_SIZE)) {
			go_home();
		}
	}

	// step 4: put num in the cursor's cell
	// no action or fixed cell
	if (num == 0 || fixed[cursorRow][cursorCol])
		return;

	// erase (num == -1) clears the cell in either mode
	if (num == -1) {
		board[cursorRow][cursorCol] = 0;
		notes[cursorRow][cursorCol] = 0;
		return;
	}

	// num is 1-9 from here on
	if (!pencil) {
		board[cursorRow][cursorCol] = num;
		lock_groups(cursorRow, cursorCol);
		if (is_solved()) record_solve();	// runs once: solving locks every cell, so no entry can come after
	} else if (board[cursorRow][cursorCol] == 0) {
		notes[cursorRow][cursorCol] ^= 1 << num; // flips the bitmask
	}
}

// Home screen: the D-pad and A, or a tap, pick Continue, a difficulty or History.
void handle_home(u32 kDown)
{
	// the frame after a difficulty was picked: its button says "Making a puzzle..." now, so make it
	if (generating >= 0) {
		int puzzle[9][9];
		generate(puzzle, generating);
		start_game(puzzle, generating);
		generating = -1;
		return;
	}

	int first = canContinue ? 0 : 1;	// skip Continue when there's no game to go back to
	int pick = -1;

	if ((kDown & KEY_DUP) && homeChoice > first) {
		homeChoice--;
	}
	if ((kDown & KEY_DDOWN) && homeChoice < 4) {
		homeChoice++;
	}
	if (kDown & KEY_A) {
		pick = homeChoice;
	}

	// touch: the button under the stylus, same rects as draw_home
	if (kDown & KEY_TOUCH) {
		touchPosition touch;
		hidTouchRead(&touch);
		for (int i = first; i < 5; i++) {
			if (inside(touch.px, touch.py, MENU_X, MENU_Y + i * (MENU_H + MENU_GAP), MENU_W, MENU_H)) {
				pick = homeChoice = i;
			}
		}
	}

	if (pick == 0) {
		screen = SCREEN_GAME;	// the game never left the globals
	} else if (pick == 4) {
		load_history();
		historyChoice = 0;
		screen = SCREEN_HISTORY;
	} else if (pick > 0) {
		generating = pick - 1;
	}
}

// History screen: the D-pad and A, or a tap, replay a solved puzzle. B or ☰ goes home.
void handle_history(u32 kDown)
{
	int pick = -1;

	if ((kDown & KEY_DUP) && historyChoice > 0) {
		historyChoice--;
	}
	if ((kDown & KEY_DDOWN) && historyChoice < historyCount - 1) {
		historyChoice++;
	}
	if ((kDown & KEY_A) && historyCount > 0) {
		pick = historyChoice;
	}
	if (kDown & KEY_B) {
		go_home();
	}

	// touch: a row on screen or the ☰ button, same rects as draw_history
	if (kDown & KEY_TOUCH) {
		touchPosition touch;
		hidTouchRead(&touch);
		int page = historyChoice / ROWS * ROWS;	// index of the first row on screen
		for (int i = 0; i < ROWS && page + i < historyCount; i++) {
			if (inside(touch.px, touch.py, ROW_X, ROW_Y + i * (ROW_H + ROW_GAP), ROW_W, ROW_H)) {
				pick = page + i;
			}
		}
		if (inside(touch.px, touch.py, SET_X, SET_Y, SET_SIZE, SET_SIZE)) {
			go_home();
		}
	}

	if (pick >= 0) {
		start_game(history[pick].givens, history[pick].difficulty);
	}
}

// Draws `str` centered inside the rectangle (x, y, w, h).
void draw_centered(C2D_TextBuf textBuf, const char* str, float x, float y, float w, float h, float scale, u32 color)
{
	C2D_Text text;
	C2D_TextParse(&text, textBuf, str);
	C2D_TextOptimize(&text);

	float textW, textH;
	C2D_TextGetDimensions(&text, scale, scale, &textW, &textH);
	// center by hand and round down, so the text starts on a whole pixel (fractional starts blur the glyphs)
	C2D_DrawText(&text, C2D_WithColor, floorf(x + (w - textW) / 2), floorf(y + (h - textH) / 2), 0, scale, scale, color);
}

// The ☰ button in the top left of the bottom screen, in the game and in History.
void draw_menu_button(void)
{
	C2D_DrawRectSolid(SET_X, SET_Y, 0, SET_SIZE, SET_SIZE, CELL_COLOR);
	for (int i = 0; i < 3; i++) {
		C2D_DrawRectSolid(SET_X + 5, SET_Y + 6 + i * 5, 0, 14, 2, THICK_COLOR);	// 3 bars, 14x2, 5px apart
	}
}

// Game, bottom screen: a zoomed view of the cursor's 3x3 box, a number pad,
// a Pen | Pencil switch and an Erase button.
void draw_bottom(C2D_TextBuf textBuf)
{
	// step 1: draw background for the 3x3 box
	C2D_DrawRectSolid(BOX_X, BOX_Y, 0, BOX_SIZE, BOX_SIZE, CELL_COLOR);

	// tint conflicting cells red, before the cursor highlight so the cursor stays visible
	for (int row = 0; row < 3; row++) {
		for (int col = 0; col < 3; col++) {
			if (is_conflict(cursorRow / 3 * 3 + row, cursorCol / 3 * 3 + col))
				C2D_DrawRectSolid(BOX_X + col * CELL_SIZE, BOX_Y + row * CELL_SIZE, 0, CELL_SIZE, CELL_SIZE, CONFLICT_BG_COLOR);
		}
	}

	// highlight the current selected cell
	C2D_DrawRectSolid(BOX_X + (cursorCol % 3) * CELL_SIZE, BOX_Y + (cursorRow % 3) * CELL_SIZE, 0, CELL_SIZE, CELL_SIZE, HIGHLIGHT_COLOR);

	// step 2: grid lines, drawn as thin rectangles
	C2D_DrawRectSolid(BOX_X + CELL_SIZE, BOX_Y, 0, 1, BOX_SIZE, THIN_COLOR);	// vertical
	C2D_DrawRectSolid(BOX_X + 2 * CELL_SIZE, BOX_Y, 0, 1, BOX_SIZE, THIN_COLOR);	// vertical
	C2D_DrawRectSolid(BOX_X, BOX_Y + CELL_SIZE, 0, BOX_SIZE, 1, THIN_COLOR);	// horizontal
	C2D_DrawRectSolid(BOX_X, BOX_Y + 2 * CELL_SIZE, 0, BOX_SIZE, 1, THIN_COLOR);	// horizontal

	// border last
	C2D_DrawRectSolid(BOX_X - 2, BOX_Y - 2, 0, 2, BOX_SIZE + 4, THICK_COLOR); // left
	C2D_DrawRectSolid(BOX_X + BOX_SIZE, BOX_Y - 2, 0, 2, BOX_SIZE + 4, THICK_COLOR); // right
	C2D_DrawRectSolid(BOX_X - 2, BOX_Y - 2, 0, BOX_SIZE + 4, 2, THICK_COLOR); // top
	C2D_DrawRectSolid(BOX_X - 2, BOX_Y + BOX_SIZE, 0, BOX_SIZE + 4, 2, THICK_COLOR); // bottom
	
	
	// step 3: 3x3 number pad to the right of the box, with gaps between keys
	for (int row = 0; row < 3; row++) {
		for (int col = 0; col < 3; col++) {
			C2D_DrawRectSolid(PAD_X + col * (KEY_SIZE + KEY_GAP), PAD_Y + row * (KEY_SIZE + KEY_GAP), 0, KEY_SIZE, KEY_SIZE, CELL_COLOR);
		}
	}

	// step 4: Pen | Pencil switch under the box, Erase button under the pad
	// switch
	C2D_DrawRectSolid(SWITCH_X, TOOL_Y, 0, SWITCH_W, TOOL_H, CELL_COLOR);
	C2D_DrawRectSolid(SWITCH_X + pencil * HALF_W, TOOL_Y, 0, HALF_W, TOOL_H, THICK_COLOR); // select switch

	// erase button
	C2D_DrawRectSolid(PAD_X, TOOL_Y, 0, PAD_SIZE, TOOL_H, CELL_COLOR);

	// ☰ button in the top left
	draw_menu_button();

	// step 5: text for pad digits, button labels, "Box N" label
	// label
	int boxRow = cursorRow / 3;
	int boxCol = cursorCol / 3;
	
	char label[6];
	snprintf(label, sizeof label, "Box %d", (boxCol + 1 + boxRow * 3));
	draw_centered(textBuf, label, 0, SET_Y, BOTTOM_WIDTH, SET_SIZE, 1.0f, THICK_COLOR);
	
	// keypad
	for (int row = 0; row < 3; row++) {
		for (int col = 0; col < 3; col++) {
			char buf[4];
			snprintf(buf, sizeof buf, "%d", row * 3 + col + 1);
			draw_centered(textBuf, buf, PAD_X + col * (KEY_SIZE + KEY_GAP), PAD_Y + row * (KEY_SIZE + KEY_GAP), KEY_SIZE, KEY_SIZE, 1.0f, THICK_COLOR);
		}
	}

	// tools
	draw_centered(textBuf, "Pen", SWITCH_X, TOOL_Y, HALF_W, TOOL_H, 0.8f, pencil ? THICK_COLOR : THIN_COLOR);
	draw_centered(textBuf, "Pencil", SWITCH_X + HALF_W, TOOL_Y, HALF_W, TOOL_H, 0.8f, pencil ? THIN_COLOR : THICK_COLOR);
	draw_centered(textBuf, "Erase", PAD_X, TOOL_Y, PAD_SIZE, TOOL_H, 0.8f, THICK_COLOR);

	// step 6: draw the digits from board[][] for the cursor's box

	for (int row = 0; row < 3; row++) {
		for (int col = 0; col < 3; col++) {
			int r = boxRow * 3 + row;
			int c = boxCol * 3 + col;
			int digit = board[r][c];

			// pencil
			if (digit == 0) {
				for (int n = 1; n <= 9; n++) {
					// only draw bitmasked numbers
					if ((notes[r][c] & (1 << n)) == 0) continue;
					// draw the current number n
					// 16px * 16px mini cells
					char buf[2];
					snprintf(buf, sizeof buf, "%d", n);
					draw_centered(textBuf, buf, BOX_X + (col * CELL_SIZE) + (n - 1) % 3 * 16, BOX_Y + (row * CELL_SIZE) + (n - 1) / 3 * 16, 16, 16, 0.5f, PEN_COLOR);
				}
				continue;
			}
			
			char buf[4];
			snprintf(buf, sizeof buf, "%d", digit);
			u32 color = fixed[r][c] ? THICK_COLOR : is_conflict(r, c) ? CONFLICT_COLOR : PEN_COLOR;
			draw_centered(textBuf, buf, BOX_X + col * CELL_SIZE, BOX_Y + row * CELL_SIZE, CELL_SIZE, CELL_SIZE, 1.0f, color);
		}
	}
}

// Game, top screen: the whole 9x9 board, the title, timer and difficulty on the left,
// "Solved!" on the right.
void draw_top(C2D_TextBuf textBuf, u32 seconds)
{
	// layout: the 9x9 board centered, a panel on each side. Lines get their own pixels, so every cell is the same size.
	const int cellSize = 23;
	const int boardSize = 9 * cellSize + 6 * 1 + 4 * 2;	// 221: 9 cells, 6 thin lines, 4 thick lines (border included)
	const int boardX = (TOP_WIDTH - boardSize) / 2;	// 89, the width of each side panel
	const int boardY = (SCREEN_HEIGHT - boardSize) / 2;	// 9, top and bottom margin

	// pos[i]: where cell i starts, from the board's edge. pos[9] = boardSize, the far edge.
	int pos[10];
	for (int i = 0; i < 10; i++) {
		pos[i] = 2 + i * (cellSize + 1) + i / 3;	// border, cells + 1px lines, +1 more per thick line passed
	}

	// step 1: background for the whole board (CELL_COLOR)
	C2D_DrawRectSolid(boardX, boardY, 0, boardSize, boardSize, CELL_COLOR);

	// step 2: highlight the cursor's block and cell
	int boxCol = cursorCol / 3 * 3;
	int boxRow = cursorRow / 3 * 3;	
	C2D_DrawRectSolid(boardX + pos[boxCol], boardY + pos[boxRow], 0, 3 * cellSize + 2, 3 * cellSize + 2, BOX_HIGHLIGHT_COLOR);	// 3 cells + 2 thin lines
	// tint conflicting cells red, before the cursor highlight so the cursor stays visible
	for (int row = 0; row < 9; row++) {
		for (int col = 0; col < 9; col++) {
			if (is_conflict(row, col))
				C2D_DrawRectSolid(boardX + pos[col], boardY + pos[row], 0, cellSize, cellSize, CONFLICT_BG_COLOR);
		}
	}
	C2D_DrawRectSolid(boardX + pos[cursorCol], boardY + pos[cursorRow], 0, cellSize, cellSize, HIGHLIGHT_COLOR);

	// step 3: thin lines between cells, 1px, just before each cell
	// left right
	for (int row = 1; row < 9; row++) {
		C2D_DrawRectSolid(boardX, boardY + pos[row] - 1, 0, boardSize, 1, THIN_COLOR);
	}
	// top bottom
	for (int col = 1; col < 9; col++) {
		C2D_DrawRectSolid(boardX + pos[col] - 1, boardY, 0, 1, boardSize, THIN_COLOR);
	}

	// step 4: thick lines every 3 cells + the outer border, 2px, just before cells 0, 3, 6 and the far edge
	// left right
	for (int row = 0; row < 4; row++) {
		C2D_DrawRectSolid(boardX, boardY + pos[row * 3] - 2, 0, boardSize, 2, THICK_COLOR);
	}
	// top bottom
	for (int col = 0; col < 4; col++) {
		C2D_DrawRectSolid(boardX + pos[col * 3] - 2, boardY, 0, 2, boardSize, THICK_COLOR);
	}

	// step 5: digits from board[][]
	// cell (row, col) is at boardX + pos[col], boardY + pos[row], cellSize x cellSize
	for (int row = 0; row < 9; row++) {
		for (int col = 0; col < 9; col++) {
			int digit = board[row][col];
			
			// 7px * 7px 
			// draw dots for readability
			if (digit == 0) {
				for (int n = 1; n <= 9; n++) {
					if ((notes[row][col] & 1 << n) != 0) {
						// add 3px padding from top left
						C2D_DrawRectSolid(3 + boardX + pos[col] + (n - 1) % 3 * 7, 3 + boardY + pos[row] + (n - 1) / 3 * 7, 0, 2, 2, PEN_COLOR);
					}
				}
				continue;
			}

			char buf[4];
			snprintf(buf, sizeof buf, "%d", digit);
			u32 color = fixed[row][col] ? THICK_COLOR : is_conflict(row, col) ? CONFLICT_COLOR : PEN_COLOR;
			draw_centered(textBuf, buf, boardX + pos[col], boardY + pos[row], cellSize, cellSize, 0.6f, color);
		}
	}

	// step 6: left panel, "Sudoku", the timer and the difficulty, centered in the space left of the board
	draw_centered(textBuf, "Sudoku", 0, boardY, boardX, 24, 0.8f, THICK_COLOR);
	char timeBuf[12];
	snprintf(timeBuf, sizeof timeBuf, "%lu:%02lu", seconds / 60, seconds % 60);
	draw_centered(textBuf, timeBuf, 0, boardY + 24, boardX, 24, 0.8f, THICK_COLOR);
	draw_centered(textBuf, DIFFICULTY_NAMES[difficulty], 0, boardY + 48, boardX, 24, 0.8f, THICK_COLOR);

	// step 7: right panel, "Solved!" when is_solved(), on the same line as the title
	if (is_solved()) {
		draw_centered(textBuf, "Solved!", boardX + boardSize, boardY, TOP_WIDTH - boardX - boardSize, 24, 0.8f, THICK_COLOR);
	}
}

// Top screen of the home and History screens: the title, and a hint under it.
void draw_title(C2D_TextBuf textBuf, const char* hint)
{
	draw_centered(textBuf, "Sudoku", 0, 70, TOP_WIDTH, 60, 1.5f, THICK_COLOR);
	draw_centered(textBuf, hint, 0, 140, TOP_WIDTH, 30, 0.7f, THICK_COLOR);
}

// Home, bottom screen: a column of buttons. Continue shows the saved game's difficulty and time,
// grayed out when there's no game.
void draw_home(C2D_TextBuf textBuf)
{
	char cont[32] = "Continue";
	if (canContinue) {
		snprintf(cont, sizeof cont, "Continue  %s %lu:%02lu", DIFFICULTY_NAMES[difficulty], frames / 60 / 60, frames / 60 % 60);
	}
	const char* labels[5] = {cont, DIFFICULTY_NAMES[0], DIFFICULTY_NAMES[1], DIFFICULTY_NAMES[2], "History"};
	if (generating >= 0) {
		labels[generating + 1] = "Making a puzzle...";
	}

	for (int i = 0; i < 5; i++) {
		int y = MENU_Y + i * (MENU_H + MENU_GAP);
		C2D_DrawRectSolid(MENU_X, y, 0, MENU_W, MENU_H, i == homeChoice ? HIGHLIGHT_COLOR : CELL_COLOR);
		draw_centered(textBuf, labels[i], MENU_X, y, MENU_W, MENU_H, 0.8f, i == 0 && !canContinue ? THIN_COLOR : THICK_COLOR);
	}
}

// History, bottom screen: the ☰ button and a label, then a page of solves, newest first: difficulty, time and date.
void draw_history(C2D_TextBuf textBuf)
{
	draw_menu_button();

	int page = historyChoice / ROWS * ROWS;	// index of the first row on screen
	char label[32] = "History";
	if (historyCount > ROWS) {
		snprintf(label, sizeof label, "History %d/%d", page / ROWS + 1, (historyCount + ROWS - 1) / ROWS);
	}
	draw_centered(textBuf, label, 0, SET_Y, BOTTOM_WIDTH, SET_SIZE, 1.0f, THICK_COLOR);

	if (historyCount == 0) {
		draw_centered(textBuf, "No solved puzzles yet", 0, ROW_Y, BOTTOM_WIDTH, ROWS * (ROW_H + ROW_GAP), 0.8f, THICK_COLOR);
		return;
	}

	for (int i = 0; i < ROWS && page + i < historyCount; i++) {
		Record* r = &history[page + i];
		int y = ROW_Y + i * (ROW_H + ROW_GAP);
		C2D_DrawRectSolid(ROW_X, y, 0, ROW_W, ROW_H, page + i == historyChoice ? HIGHLIGHT_COLOR : CELL_COLOR);

		char timeBuf[12], dateBuf[12];
		snprintf(timeBuf, sizeof timeBuf, "%lu:%02lu", r->seconds / 60, r->seconds % 60);
		strftime(dateBuf, sizeof dateBuf, "%b %d", localtime(&r->date));
		const char* columns[3] = {DIFFICULTY_NAMES[r->difficulty], timeBuf, dateBuf};
		for (int c = 0; c < 3; c++) {
			draw_centered(textBuf, columns[c], ROW_X + c * ROW_W / 3, y, ROW_W / 3, ROW_H, 0.7f, THICK_COLOR);
		}
	}
}

int main(int argc, char* argv[])
{
	gfxInitDefault();
	C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
	C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
	C2D_Prepare();

	C3D_RenderTarget* top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
	C3D_RenderTarget* bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
	C2D_TextBuf textBuf = C2D_TextBufNew(1024);	// room for 256 glyphs per frame

	srand(time(NULL));	// a different puzzle each launch
	// the save and history files go in sdmc:/3ds/sudoku. mkdir fails harmlessly when a folder exists.
	mkdir("sdmc:/3ds", 0777);
	mkdir("sdmc:/3ds/sudoku", 0777);
	canContinue = load_game();
	go_home();

	while (aptMainLoop())
	{
		hidScanInput();
		u32 kDown = hidKeysDown();

		// START quits from the home screen, and goes back to it from the others
		if (kDown & KEY_START) {
			if (screen == SCREEN_HOME)
				break;
			go_home();
		} else if (screen == SCREEN_HOME) {
			handle_home(kDown);
		} else if (screen == SCREEN_GAME) {
			handle_input(kDown);
		} else {
			handle_history(kDown);
		}

		if (screen == SCREEN_GAME && !is_solved()) frames++; // the timer runs only while an unsolved game is on screen

		C2D_TextBufClear(textBuf);
		C3D_FrameBegin(C3D_FRAME_SYNCDRAW);

		C2D_TargetClear(top, WHITE);
		C2D_SceneBegin(top);
		if (screen == SCREEN_GAME) {
			draw_top(textBuf, frames / 60);
		} else {
			draw_title(textBuf, screen == SCREEN_HOME ? "START: quit" : "A: replay   B: back");
		}

		C2D_TargetClear(bottom, WHITE);
		C2D_SceneBegin(bottom);
		if (screen == SCREEN_HOME) {
			draw_home(textBuf);
		} else if (screen == SCREEN_GAME) {
			draw_bottom(textBuf);
		} else {
			draw_history(textBuf);
		}

		C3D_FrameEnd(0);	// also swaps buffers and waits for vblank
	}

	if (canContinue) save_game();	// closing from the HOME menu or powering off mid-game never goes through go_home

	C2D_TextBufDelete(textBuf);
	C2D_Fini();
	C3D_Fini();
	gfxExit();
	return 0;
}
