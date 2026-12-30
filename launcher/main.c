//              ---- main.c ----
// this source code (making up part of the terminal)
// is copyright 2026 Scott Parlane
// SPDX-License-Identifier: GPL-3.0-only

// A small window to choose a program in, or to type its name and arguments, which it starts. (The graphics engine starts this,
// for alt and F2.) What it starts gets a terminal if it needs one

#include <dirent.h>
#include <unistd.h>

#include "stdio.h"
#include "stdlib.h"
#include "string.h"
#include "extra/diag.h"
#include "auth/auth.h"
#include "graphics/widget.h"
#include "loader/start.h"

#define COLUMNS 48
#define ROWS 10
#define WORDS 64
#define LINE_MAX_LENGTH 512
#define PROGRAMS "/bfos/progs:/tools/bin" // (as libauth has it, when there's no PATH)

static char **names = NULL; // all the programs there are, in order
static size_t count_names = 0, room = 0;
static widget *line, *list, *label;

static void add_name(const char *name){
	const size_t length = strlen(name), end = (length > 4 && strcmp(name + length - 4, ".bin") == 0) ? length - 4 : length;
	if(count_names == room){
		char **more = realloc(names, (2 * room + 64) * sizeof(*more));
		if(more == NULL){
			return;
		}
		names = more;
		room = 2 * room + 64;
	}
	char *copy = malloc(end + 1);
	if(copy != NULL){
		memcpy(copy, name, end);
		copy[end] = '\0';
		names[count_names++] = copy;
	}
}

static int compare(const void *a, const void *b){
	return strcmp(*(char *const *)a, *(char *const *)b);
}

static void find_names(void){
	const char *path = getenv("PATH");
	char *paths = malloc(strlen((path != NULL) ? path : PROGRAMS) + 1), *rest;
	if(paths == NULL){
		return;
	}
	strcpy(paths, (path != NULL) ? path : PROGRAMS);
	for(const char *where = strtok_r(paths, ":", &rest); where != NULL; where = strtok_r(NULL, ":", &rest)){
		DIR *d = opendir(where);
		const struct dirent *entry;
		while(d != NULL && (entry = readdir(d)) != NULL){
			if(entry->d_name[0] != '.'){
				add_name(entry->d_name);
			}
		}
		if(d != NULL){
			closedir(d);
		}
	}
	free(paths);
	qsort(names, count_names, sizeof(*names), compare);
}

// Those that start with what's typed
static void show_names(widget *w, void *data){
	const char *typed = widget_entry_text(line);
	(void)w;
	(void)data;
	widget_list_clear(list);
	for(size_t i = 0; i < count_names; i++){
		if(strncmp(names[i], typed, strlen(typed)) == 0 && (i == 0 || strcmp(names[i], names[i - 1]) != 0)){
			widget_list_add(list, names[i]);
		}
	}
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

static void start(widget *w, void *data){
	static char terminal[] = "terminal", later[] = "--later";
	char typed[LINE_MAX_LENGTH], *words[WORDS + 2] = { terminal, later };
	(void)data;
	if(strlen(widget_entry_text(line)) >= sizeof(typed)){
		widget_label_set(label, "That's too long");
		return;
	}
	strcpy(typed, widget_entry_text(line));
	const int count = split(typed, &words[2], WORDS);
	if(count <= 0){
		widget_label_set(label, (count == 0) ? "What should it start ?" : "There's a quote that doesn't end");
		return;
	}
	program_details d = { .name = terminal, .count = count + 2, .arguments = words, .environment = environ, .files = "" };
	if(program_run_with(&d, NULL)){ // (the terminal says so if there isn't one with that name)
		widget_window_free(widget_window_of(w));
	}else{
		widget_label_set(label, "Sorry, that can't be started");
	}
}

static void choose(widget *w, void *data){
	(void)data;
	widget_entry_set(line, widget_list_text(w, widget_list_chosen(w)));
}

static void cancel(widget *w, void *data){
	(void)data;
	widget_window_free(widget_window_of(w));
}

int main(void){
	set_description("launcher");
	if(!auth_init_connect() || !auth_offer_service("launcher") || !widget_open()){
		return 1; // (there's one already, or there's nowhere to show it)
	}
	label = widget_label("Start a program (and any arguments):");
	line = widget_entry("", COLUMNS, show_names, start, NULL);
	list = widget_list(COLUMNS, ROWS, choose, start, NULL);
	widget *stop = widget_button("Cancel", cancel, NULL), *box = widget_rows(), *buttons = widget_columns();
	widget_add(widget_add(widget_add(buttons, widget_space()), stop), widget_button("Start", start, NULL));
	widget_add(widget_add(box, label), widget_grow(line, true, false));
	widget_add(widget_add(box, widget_grow(list, true, true)), buttons);
	widget_window *window = (label != NULL && line != NULL && list != NULL) ? widget_window_new("Start a program", box) : NULL;
	if(window == NULL){
		return 1;
	}
	widget_window_escape(window, stop);
	find_names();
	show_names(line, NULL);
	return widget_run() ? 0 : 1;
}
