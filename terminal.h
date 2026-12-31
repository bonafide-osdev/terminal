//              ---- terminal.h ----
// this source code (making up part of the terminal)
// is copyright 2026 Scott Parlane
// SPDX-License-Identifier: GPL-3.0-only

#ifndef terminal_h
#define terminal_h

#include "sys/types.h"
#include "console/console.h"
#include "graphics/ge.h"

// ---- main.c ----
// A key was pressed in the window
void type_key(u8 value, u32 keymasks);
// All of this was
void type_text(const char *text, size_t length);
// Show what was there before: this many rows further back
void look_back(int rows);
void stop_program(void);
// The window's large enough for this many characters now
void change_size(u32 width, u32 height);

// ---- screen.c: the window ----
// Some of the console's rows have changed. The first of these makes the window. false: there can't be one
bool screen_show(const console_view_answer *a);
void screen_close(void);
void screen_event(const ge_event *e);

#endif
