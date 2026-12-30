//              ---- main.c ----
// this source code (making up part of the terminal)
// is copyright 2026 Scott Parlane
// SPDX-License-Identifier: GPL-3.0-only

// A small window to type a program's name and arguments in, which it starts. (The graphics engine starts this, for alt and F2.)
// What it starts gets a terminal if it needs one

#include <unistd.h>

#include "stdio.h"
#include "stdlib.h"
#include "string.h"
#include "extra/diag.h"
#include "auth/auth.h"
#include "con/keys.h"
#include "graphics/ge.h"
#include "loader/start.h"

#define PAPER DRAW_RGB(0xE8, 0xE8, 0xE4)
#define BOX DRAW_RGB(0xFF, 0xFF, 0xFF)
#define BOX_EDGE DRAW_RGB(0x90, 0x90, 0x90)
#define INK DRAW_RGB(0x18, 0x18, 0x18)
#define WRONG DRAW_RGB(0xB0, 0x20, 0x20)
#define COLUMNS 48 // of what's typed that can be seen
#define WORDS 64

static char typed[512];
static size_t length = 0;
static const char *wrong = NULL; // what was wrong with the last

static void text(ge_window *w, const draw_font *font, int row, const char *what, draw_colour colour){
	draw_text(&w->picture, font, font->width, font->height / 2 + row * font->height, what, strlen(what), colour, PAPER);
}

static void draw(ge_window *w, const draw_font *font){
	const int line = font->height, column = font->width, top = line / 2 + line + line / 2;
	const size_t from = (length < COLUMNS) ? 0 : length - COLUMNS + 1; // (the end of it is what matters)
	draw_fill(&w->picture, 0, 0, w->picture.width, w->picture.height, PAPER);
	text(w, font, 0, "Start a program (and any arguments):", INK);
	draw_fill(&w->picture, column - 4, top - 4, COLUMNS * column + 8, line + 8, BOX_EDGE);
	draw_fill(&w->picture, column - 3, top - 3, COLUMNS * column + 6, line + 6, BOX);
	draw_text(&w->picture, font, column, top, &typed[from], length - from, INK, BOX);
	draw_fill(&w->picture, column + (length - from) * column, top, 2, line, INK);
	text(w, font, 3, (wrong != NULL) ? wrong : "Enter starts it, and Escape closes this", (wrong != NULL) ? WRONG : INK);
	ge_changed(w, 0, 0, w->picture.width, w->picture.height);
	ge_show(w);
}

// Take it apart, at the spaces that aren't in quotes. Returns how many there are (-1: there's a quote that doesn't end, or
// too many)
static int split(char *from, char **words, int most){
	int count = 0;
	char quote = '\0', *to = from;
	bool in = false;
	for(; *from != '\0'; from++){
		if(quote == '\0' && *from == ' '){
			if(in){
				*to++ = '\0';
			}
			in = false;
			continue;
		}
		if(!in){
			if(count == most){
				return -1;
			}
			words[count++] = to;
			in = true;
		}
		if(quote != '\0' && *from == quote){
			quote = '\0';
		}else if(quote == '\0' && (*from == '"' || *from == '\'')){
			quote = *from;
		}else{
			*to++ = *from;
		}
	}
	*to = '\0';
	return (quote != '\0') ? -1 : count;
}

// NULL: it's started. (The terminal says so if there isn't one with that name)
static const char *start(void){
	static char terminal[] = "terminal", later[] = "--later";
	char line[sizeof(typed)], *words[WORDS + 2] = { terminal, later };
	strcpy(line, typed);
	const int count = split(line, &words[2], WORDS);
	if(count <= 0){
		return (count == 0) ? "What should it start ?" : "There's a quote that doesn't end";
	}
	program_details d = { .name = terminal, .count = count + 2, .arguments = words, .environment = environ, .files = "" };
	return program_run_with(&d, NULL) ? NULL : "Sorry, that can't be started";
}

int main(void){
	ge_event e;
	u32 screen_width, screen_height;
	set_description("launcher");
	if(!auth_init_connect() || !auth_offer_service("launcher") || !ge_open()){
		return 1; // (there's one already, or there's nowhere to show it)
	}
	ge_screen(&screen_width, &screen_height);
	const draw_font *font = draw_font_for(screen_width);
	const u32 width = (COLUMNS + 2) * font->width, height = 5 * font->height;
	ge_window *w = ge_window_new("Start a program", width, height);
	if(w == NULL){
		return 1;
	}
	ge_limits(w, width, height, width, height);
	draw(w, font);
	while(ge_wait(&e)){
		if(e.type == GE_CLOSE){
			break;
		}
		if(e.type != GE_KEY || !e.pressed){
			continue;
		}
		wrong = NULL;
		if(e.key == KEY_ESCAPE){
			break;
		}else if(e.character == '\n'){
			if(e.again){
				continue;
			}
			wrong = start();
			if(wrong == NULL){
				break;
			}
		}else if(e.character == '\b'){
			length -= (length > 0) ? 1 : 0;
			typed[length] = '\0';
		}else if(e.character >= ' ' && length < sizeof(typed) - 1){
			typed[length++] = e.character;
			typed[length] = '\0';
		}
		draw(w, font);
	}
	ge_window_free(w);
	return 0;
}
