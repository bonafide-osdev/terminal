//              ---- main.c ----
// this source code (making up part of the terminal)
// is copyright 2026 Scott Parlane
// SPDX-License-Identifier: GPL-3.0-only

// A window with one of the console's virtual consoles in it: terminal [--later] [PROGRAM [ARGUMENTS]]. (No program: crash.)
//
// Some programs make a console of their own, and others only print. We have a place for a console, and the program is told
// which it is, so one that it makes is shown here. For one that only prints, crash's little "terminal.bin" is started
// instead, which makes a console and starts the program. (--later: that's not until it has something to print, so a program
// that has windows of its own doesn't get one of these too)

#include <unistd.h>

#include "stdio.h"
#include "stdlib.h"
#include "string.h"
#include "sys/os.h"
#include "extra/diag.h"
#include "auth/auth.h"
#include "loader/start.h"

#include "terminal.h"

#define FOR_PROGRAMS "/bfos/progs/terminal.bin"

static cap_id console_cap = { CAP_ALL };
static u64 place = 0;
static program running;
static bool over = false;

// ---- The console ----
static bool ask(void){
	console_view cv = { { CONSOLE_VIEW_US, sizeof(cv) - sizeof(console_packet) }, place };
	return ipc_reply(console_cap, &cv, sizeof(cv), NULL, 0);
}

static bool find_place(void){
	union {
		console_view_answer a;
		u8 room[sizeof(console_view_answer) + CONSOLE_VIEW_TEXT];
	} m;
	cap_id from = console_cap = auth_get_service("console");
	if(console_cap.id == CAP_ALL || !ask()){
		return false;
	}
	size_t size;
	while((size = ipc_recv(&from, &m, sizeof(m), NULL, 0, true)) == 0){
		yield(); // (NPM's doesn't wait)
	}
	if(size < sizeof(m.a) || m.a.header.type != CONSOLE_VIEW_US || m.a.place == 0){
		return false;
	}
	place = m.a.place;
	return ask();
}

static void from_console(const console_view_answer *a, size_t size){
	if(size < sizeof(*a) || a->header.type != CONSOLE_VIEW_US || size - sizeof(*a) != (size_t)a->rows * a->width){
		return;
	}
	if(a->width == 0){
		screen_close(); // (that console's gone. There could be another)
	}else if(!screen_show(a)){
		printf("TERMINAL: it can't have a window\n");
		over = true;
	}
	ask(); // (now that there's room for more)
}

void type_key(u8 value, u32 keymasks){
	console_view_key cvk = { { CONSOLE_VIEW_KEY_US, sizeof(cvk) - sizeof(console_packet) }, place, keymasks, value, { 0 } };
	ipc_reply(console_cap, &cvk, sizeof(cvk), NULL, 0);
}

void type_text(const char *text, size_t length){
	union {
		console_view_type cvt;
		u8 room[sizeof(console_view_type) + CONSOLE_MAX_OUTPUT];
	} m;
	for(size_t at = 0; at < length;){
		const size_t size = (length - at < CONSOLE_MAX_OUTPUT) ? length - at : CONSOLE_MAX_OUTPUT;
		m.cvt.header = (console_packet){ CONSOLE_VIEW_TYPE_US, sizeof(m.cvt) - sizeof(console_packet) + size };
		m.cvt.place = place;
		memcpy(m.cvt.text, text + at, size);
		while(!ipc_reply(console_cap, &m, sizeof(m.cvt) + size, NULL, 0)){ // (too much is waiting for it already)
			if(over){
				return;
			}
			usleep(10000);
		}
		at += size;
	}
}

void look_back(int rows){
	console_view_back cvb = { { CONSOLE_VIEW_BACK_US, sizeof(cvb) - sizeof(console_packet) }, place, rows, 0 };
	ipc_reply(console_cap, &cvb, sizeof(cvb), NULL, 0);
}

void change_size(u32 width, u32 height){
	console_view_size cvs = { { CONSOLE_VIEW_SIZE_US, sizeof(cvs) - sizeof(console_packet) }, place, width, height };
	while(!ipc_reply(console_cap, &cvs, sizeof(cvs), NULL, 0) && !over){ // (it has to have the last of these)
		usleep(10000);
	}
}

// ---- The program ----
static bool start(int count, char **arguments, bool later){
	static char crash[] = "crash", apart[] = "terminal", option[] = "--later";
	char **all = calloc(count + 3, sizeof(*all)), where[20];
	int i = 0;
	if(all == NULL){
		return false;
	}
	program_details d = { .name = crash, .files = "", .apart = true };
	if(count > 0){
		d.name = FOR_PROGRAMS;
		all[i++] = apart;
		if(later){
			all[i++] = option;
		}
		memcpy(&all[i], arguments, count * sizeof(all[0]));
		i += count;
	}else{
		all[i++] = crash;
	}
	snprintf(where, sizeof(where), "%llx", (unsigned long long)place);
	setenv(CONSOLE_PLACE, where, 1);
	d.arguments = all;
	d.count = i;
	d.environment = environ;
	const bool ok = program_run_with(&d, &running);
	free(all);
	return ok;
}

// Its window was closed, so it should end. What it's running gets the first Ctrl-C, and hasn't a choice about the second
void stop_program(void){
	type_key('c', CONSOLE_KP_CTRL);
	type_key('c', CONSOLE_KP_CTRL);
	usleep(200000);
	process_destroy(running.process);
	over = true;
}

static void other(cap_id from, const void *message, size_t size){
	if(from.id == console_cap.id && size != 0){
		from_console(message, size);
	}else if(size == 0 && (from.id == console_cap.id || from.id == running.process.id)){
		over = true;
	}
}

int main(int argc, char **argv){
	const bool later = argc > 1 && strcmp(argv[1], "--later") == 0;
	const int first = later ? 2 : 1;
	ge_event e;
	set_description("terminal");
	if(!auth_init_connect() || !ge_open() || !ge_others(other)){
		printf("TERMINAL: there's nothing here that shows windows\n");
		return 1;
	}
	if(!find_place()){
		printf("TERMINAL: the console won't let it show one\n");
		return 1;
	}
	if(!start((argc > first) ? argc - first : 0, &argv[first], later)){
		printf("TERMINAL: couldn't start a program\n");
		return 1;
	}
	while(!over && ge_wait(&e)){
		if(e.type != GE_OTHER){
			screen_event(&e);
		}
	}
	screen_close();
	return 0;
}
