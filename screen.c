//              ---- screen.c ----
// this source code (making up part of the terminal)
// is copyright 2026 Scott Parlane
// SPDX-License-Identifier: GPL-3.0-only

// What's in the window: rows of text, and a cursor

#include "stdlib.h"
#include "string.h"
#include "con/keys.h"

#include "terminal.h"

#define PAPER DRAW_RGB(0x18, 0x18, 0x1C)
#define INK DRAW_RGB(0xD8, 0xD8, 0xD8)
#define CURSOR_AWAY DRAW_RGB(0x70, 0x70, 0x70) // (keys aren't for this window)
#define EDGE 4 // (around the text)
#define BAR DRAW_RGB(0x1E, 0x82, 0x6E)
#define WHEEL_ROWS 3 // for each notch

static ge_window *window = NULL;
static const draw_font *font;
static u32 width, height; // in characters
static char *text = NULL; // what's in it now: height rows of width characters
static u32 cursor_x, cursor_y;
static bool keyboard = false;
// What's been chosen with the mouse, to copy: from one place to another, which can be before it. (In characters from the top)
static bool choosing = false; // the button's still held
static size_t chosen_from, chosen_to; // (the same: nothing is)
static u32 back = 0, most = 0; // how far back this is, and could be
static u32 want_width, want_height; // how large someone wants the window, in pixels (0: they haven't said)

static bool is_chosen(size_t at){
	return (at >= chosen_from) != (at >= chosen_to);
}

static void draw_cells(u32 x, u32 y, u32 count){
	const int left = EDGE + x * font->width, top = EDGE + y * font->height;
	for(u32 i = 0, same = 1; i < count; i += same, same = 1){ // (those that are chosen are the other way around)
		const size_t at = (size_t)y * width + x + i;
		const bool chosen = is_chosen(at);
		while(i + same < count && is_chosen(at + same) == chosen){
			same++;
		}
		draw_text(&window->picture, font, left + i * font->width, top, &text[at], same, chosen ? PAPER : INK, chosen ? INK : PAPER);
	}
	if(y == cursor_y && cursor_x >= x && cursor_x < x + count){
		const char *under = &text[(size_t)y * width + cursor_x];
		draw_text(&window->picture, font, EDGE + cursor_x * font->width, top, under, 1, PAPER, keyboard ? INK : CURSOR_AWAY);
	}
	ge_changed(window, left, top, count * font->width, font->height);
}

static void draw_cursor(void){
	if(cursor_x < width && cursor_y < height){ // (it's past the end of a row that's full)
		draw_cells(cursor_x, cursor_y, 1);
	}
}

static void choose(size_t from, size_t to){
	if(from != chosen_from || to != chosen_to){
		chosen_from = from;
		chosen_to = to;
		for(u32 y = 0; y < height; y++){
			draw_cells(0, y, width);
		}
	}
}

// The place between two characters that's nearest to this
static size_t place_at(int x, int y){
	const int column = (x - EDGE + (int)font->width / 2) / (int)font->width, row = (y - EDGE) / (int)font->height;
	if(y < EDGE){
		return 0;
	}else if(row >= (int)height){
		return (size_t)width * height;
	}
	return (size_t)row * width + ((x < EDGE) ? 0 : (column > (int)width) ? width : (u32)column);
}

// Without the spaces at the end of a row. One that's full goes on in the next, so there's no new line after it
static void copy_chosen(void){
	const size_t from = (chosen_from < chosen_to) ? chosen_from : chosen_to, to = (chosen_from < chosen_to) ? chosen_to : chosen_from;
	char *copy = malloc(to - from + height + 1);
	size_t length = 0;
	if(copy == NULL || from == to){
		free(copy);
		return;
	}
	for(size_t at = from; at < to;){
		const size_t next = (at / width + 1) * width, end = (next < to) ? next : to;
		size_t last = end;
		while(last > at && text[last - 1] == ' '){
			last--;
		}
		memcpy(copy + length, text + at, last - at);
		length += last - at;
		if(end == next && end < to && last < next){
			copy[length++] = '\n';
		}
		at = end;
	}
	ge_copy(copy, length);
	free(copy);
}

static void paste(void){
	char *what = ge_paste();
	if(what != NULL){
		type_text(what, strlen(what));
		free(what);
	}
}

// How far back it is, at the right edge. (Nothing, if it's the latest)
static void draw_bar(void){
	const u32 rows = most + height, room = window->picture.height;
	const int size = (int)((u64)room * height / rows), top = (int)((u64)room * (most - back) / rows);
	const int left = window->picture.width - EDGE + 1;
	draw_fill(&window->picture, left, 0, EDGE - 1, room, PAPER);
	if(back != 0){
		draw_fill(&window->picture, left, top, EDGE - 1, (size < EDGE) ? EDGE : size, BAR);
	}
	ge_changed(window, left, 0, EDGE - 1, room);
}

// ---- How large it is ----
#define LEAST_WIDTH 20 // (in characters)
#define LEAST_HEIGHT 3

static u32 characters(u32 pixels, u32 each, u32 least){
	const u32 count = (pixels > 2 * EDGE) ? (pixels - 2 * EDGE) / each : 0;
	return (count < least) ? least : (count > CONSOLE_SIZE_MAX) ? CONSOLE_SIZE_MAX : count;
}

static void draw_all(void){
	const u32 wide = window->picture.width, high = window->picture.height;
	draw_fill(&window->picture, 0, 0, wide, high, PAPER);
	ge_changed(window, 0, 0, wide, high);
	for(u32 y = 0; y < height; y++){
		draw_cells(0, y, width);
	}
	draw_bar();
}

// There's a console here of another size, or the first one, so there's nothing in it yet
static bool new_text(const console_view_answer *a){
	char *room = malloc((size_t)a->width * a->height);
	if(room == NULL){
		return false;
	}
	free(text);
	text = room;
	width = a->width;
	height = a->height;
	memset(text, ' ', (size_t)width * height);
	cursor_x = width; // (it isn't drawn until we know where it is)
	cursor_y = height;
	chosen_from = chosen_to = 0;
	choosing = false;
	back = most = 0;
	return true;
}

static bool open_window(const console_view_answer *a){
	u32 screen_width, screen_height;
	ge_screen(&screen_width, &screen_height);
	font = draw_font_for(screen_width);
	want_width = want_height = 0;
	if(!new_text(a)){
		return false;
	}
	window = ge_window_new(a->name, width * font->width + 2 * EDGE, height * font->height + 2 * EDGE);
	if(window == NULL){
		free(text);
		text = NULL;
		return false;
	}
	ge_limits(window, LEAST_WIDTH * font->width + 2 * EDGE, LEAST_HEIGHT * font->height + 2 * EDGE, 0, 0);
	draw_all();
	return true;
}

// The console's another size now. The window has what someone asked for, if that's why, and otherwise it's just large enough
static bool other_size(const console_view_answer *a){
	if(!new_text(a)){
		return false;
	}
	const bool ours = want_width != 0 && characters(want_width, font->width, LEAST_WIDTH) == width &&
		characters(want_height, font->height, LEAST_HEIGHT) == height;
	const u32 wide = ours ? want_width : width * font->width + 2 * EDGE, high = ours ? want_height : height * font->height + 2 * EDGE;
	if((wide != window->picture.width || high != window->picture.height) && !ge_size(window, wide, high)){
		return false;
	}
	draw_all();
	return true;
}

static void window_sized(u32 wide, u32 high){
	const u32 across = characters(wide, font->width, LEAST_WIDTH), down = characters(high, font->height, LEAST_HEIGHT);
	// (the picture has to have room for them, whatever's asked for)
	const u32 least_wide = LEAST_WIDTH * font->width + 2 * EDGE, least_high = LEAST_HEIGHT * font->height + 2 * EDGE;
	want_width = (wide < least_wide) ? least_wide : wide;
	want_height = (high < least_high) ? least_high : high;
	if(across != width || down != height){
		change_size(across, down); // (the window's that size once the console is, so it's never empty)
	}else if((want_width != window->picture.width || want_height != window->picture.height) && ge_size(window, want_width, want_height)){
		draw_all();
		ge_show(window);
	}
}

// Only what's different is drawn. (A row can have a few characters changed in the middle, or just one that was typed)
static void show_row(u32 y, const char *row){
	char *old = &text[(size_t)y * width];
	u32 first = 0, end = width;
	while(first < end && row[first] == old[first]){
		first++;
	}
	while(end > first && row[end - 1] == old[end - 1]){
		end--;
	}
	if(first < end){
		choosing = false;
		choose(0, 0); // (it isn't what they chose any more)
		memcpy(&old[first], &row[first], end - first);
		draw_cells(first, y, end - first);
	}
}

bool screen_show(const console_view_answer *a){
	if(window != NULL && (a->width != width || a->height != height)){
		if(!other_size(a)){
			return false;
		}
	}
	if(window == NULL && !open_window(a)){
		return false;
	}
	const u32 old_x = cursor_x, old_y = cursor_y;
	cursor_x = a->cursor_x;
	cursor_y = a->cursor_y;
	for(u32 i = 0; i < a->rows && a->row + i < height; i++){
		show_row(a->row + i, &a->text[(size_t)i * width]);
	}
	if(old_x != cursor_x || old_y != cursor_y){
		if(old_x < width && old_y < height){
			draw_cells(old_x, old_y, 1);
		}
		draw_cursor();
	}
	if(back != a->back || (back != 0 && most != a->most)){
		back = a->back;
		most = a->most;
		draw_bar();
	}
	ge_show(window);
	return true;
}

void screen_close(void){
	if(window != NULL){
		ge_window_free(window);
		window = NULL;
		free(text);
		text = NULL;
		keyboard = false;
	}
}

static u32 keymasks_of(u32 modifiers){
	return ((modifiers & SESSION_MODIFIER_SHIFT) ? CONSOLE_KP_SHIFT : 0) | ((modifiers & SESSION_MODIFIER_CTRL) ? CONSOLE_KP_CTRL : 0) |
		((modifiers & SESSION_MODIFIER_ALT) ? CONSOLE_KP_ALT : 0) | ((modifiers & SESSION_MODIFIER_SUPER) ? CONSOLE_KP_SUPER : 0) |
		((modifiers & SESSION_MODIFIER_NUM_LOCK) ? CONSOLE_KP_NUM_LOCK : 0) |
		((modifiers & SESSION_MODIFIER_CAPS_LOCK) ? CONSOLE_KP_CAPS_LOCK : 0);
}

void screen_event(const ge_event *e){
	if(window == NULL || e->window != window){
		return;
	}
	if(e->type == GE_KEY && e->pressed){
		const u32 keymasks = keymasks_of(e->modifiers);
		if((keymasks & CONSOLE_KP_SHIFT) && (e->key == KEY_PAGE_UP || e->key == KEY_PAGE_DOWN)){
			look_back((e->key == KEY_PAGE_UP) ? (int)height - 1 : 1 - (int)height);
			return;
		}
		if((keymasks & CONSOLE_KP_SHIFT) && (keymasks & CONSOLE_KP_CTRL) && (e->key == KEY_C || e->key == KEY_V)){
			if(e->again){
				return;
			}
			if(e->key == KEY_C){
				copy_chosen();
			}else{
				paste();
			}
			return;
		}
		const u8 value = con_key_value(e->key, keymasks);
		if(value != 0){
			type_key(value, keymasks);
		}
	}else if(e->type == GE_BUTTON && e->button == 0){
		choosing = e->pressed;
		if(e->pressed){
			choose(place_at(e->x, e->y), place_at(e->x, e->y));
			ge_show(window);
		}
	}else if(e->type == GE_MOVE && choosing){
		choose(chosen_from, place_at(e->x, e->y));
		ge_show(window);
	}else if(e->type == GE_WHEEL){
		static int turned = 0; // (some mice say less than a notch at a time)
		turned += e->y;
		look_back(-(turned / CONSOLE_WHEEL_NOTCH) * WHEEL_ROWS);
		turned %= CONSOLE_WHEEL_NOTCH;
	}else if(e->type == GE_KEYBOARD){
		keyboard = e->pressed;
		draw_cursor();
		ge_show(window);
	}else if(e->type == GE_SIZE){
		window_sized(e->x, e->y);
	}else if(e->type == GE_CLOSE){
		stop_program();
	}
}
