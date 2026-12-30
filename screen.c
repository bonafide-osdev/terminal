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

static ge_window *window = NULL;
static const draw_font *font;
static u32 width, height; // in characters
static char *text = NULL; // what's in it now: height rows of width characters
static u32 cursor_x, cursor_y;
static bool keyboard = false;

static void draw_cells(u32 x, u32 y, u32 count){
	const int left = EDGE + x * font->width, top = EDGE + y * font->height;
	draw_text(&window->picture, font, left, top, &text[(size_t)y * width + x], count, INK, PAPER);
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

static bool open_window(const console_view_answer *a){
	u32 screen_width, screen_height;
	ge_screen(&screen_width, &screen_height);
	font = draw_font_for(screen_width);
	width = a->width;
	height = a->height;
	cursor_x = cursor_y = 0;
	text = malloc((size_t)width * height);
	const u32 wide = width * font->width + 2 * EDGE, high = height * font->height + 2 * EDGE;
	window = (text != NULL) ? ge_window_new(a->name, wide, high) : NULL;
	if(window == NULL){
		free(text);
		text = NULL;
		return false;
	}
	memset(text, ' ', (size_t)width * height);
	ge_limits(window, wide, high, wide, high);
	draw_fill(&window->picture, 0, 0, wide, high, PAPER);
	ge_changed(window, 0, 0, wide, high);
	return true;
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
		memcpy(&old[first], &row[first], end - first);
		draw_cells(first, y, end - first);
	}
}

bool screen_show(const console_view_answer *a){
	if(window != NULL && (a->width != width || a->height != height)){
		screen_close(); // (it's another console)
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
		if(old_x < width){
			draw_cells(old_x, old_y, 1);
		}
		draw_cursor();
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
		const u8 value = con_key_value(e->key, keymasks);
		if(value != 0){
			type_key(value, keymasks);
		}
	}else if(e->type == GE_KEYBOARD){
		keyboard = e->pressed;
		draw_cursor();
		ge_show(window);
	}else if(e->type == GE_CLOSE){
		stop_program();
	}
}
