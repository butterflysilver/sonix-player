#include "main_menu.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "src/gui/audio/dacpage.h"
#include "src/gui/audio/metronomepage.h"
#include "src/gui/ebook/ebookpage.h"
#include "src/gui/flappybird/flappybird.h"
#include "src/gui/gearboy/gearboypage.h"
#include "src/gui/library/audiobooks.h"
#include "src/gui/library/filespage.h"
#include "src/gui/fonts/fonts.h"
#include "src/gui/shell/gridpage.h"
#include "src/gui/shell/gui.h"
#include "src/gui/shell/icons.h"
#include "src/gui/shell/morepage.h"
#include "src/gui/shell/theme.h"
#include "src/gui/shell/toast.h"
#include "src/gui/library/music.h"
#include "src/gui/readalong/readalong.h"
#include "src/gui/settings/settings.h"
#include "src/gui/streaming/streaming.h"
#include "src/gui/wireless/wireless.h"
#include "src/gui/shell/switcher.h"
#include "src/system/core/config.h"
#include "src/system/core/lang.h"

#include "lvgl/lvgl.h"

lv_obj_t *main_menu_screen;

// ---------------------------------------------------------------------------
// A menu of the owner's choosing
//
// The main menu is six tiles unless it is told otherwise. A player set up for
// a child wants fewer, and wants the games on the first page instead of behind
// More. So the list of tiles can be given, by tag and in order:
//
//   - `Tiles/menu.txt` at the root of the card, one tag per line or separated
//     by commas. Read once at start-up and remembered, so a card that is slow
//     to mount or out of the slot does not bring the full menu back.
//   - `[ui] menu` in device_config.ini, which is where the above is kept.
//   - SONIX_MENU_DEFAULT, a string compiled in (-DSONIX_MENU_DEFAULT='"..."'
//     added to CFLAGS), for an image that starts out with the short menu
//     before any card is in. Empty unless given.
//
// A line holding only `full` puts the six tiles back.
//
// Any tile of the main menu or of the More page can be named. Music, when it
// is listed, goes first, since the Artwork style gives the first tile the top
// of the page. Unknown tags are skipped, and a list with nothing usable in it
// is the full menu.
//
// Settings is always reachable, but on a short menu it is not a tile unless
// the list names it: a short menu is usually a child's, and the firmware
// update and everything else a grown-up needs should not sit under a tile a
// small finger lands on. Instead it is a small dim word under the grid that
// opens only when held for about a second; a tap on it just says so.
// ---------------------------------------------------------------------------

#ifndef SONIX_MENU_DEFAULT
#define SONIX_MENU_DEFAULT ""
#endif

#define MENU_CARD_FILE "Tiles/menu.txt"
#define MENU_MAX 12

static const grid_entry_t *known_entry(const char *tag) {
	static const grid_entry_t known[] = {
		{"music", &icon_menu_music, &music_screen, NULL},
		{"streaming", &icon_menu_streaming, &streaming_screen, NULL},
		{"wireless", &icon_menu_wireless, &wireless_screen, NULL},
		{"audiobooks", &icon_menu_audiobooks, &audiobooks_screen, NULL},
		{"more", &icon_menu_more, &morepage_screen, NULL},
		{"settings", &icon_menu_settings, &settings_screen, NULL},
		// The More page's tiles, with the same targets as it gives them.
		{"dac", &icon_menu_dac, &dacpage_screen, NULL},
#if GB_CORE
		{"gearboy", &icon_menu_gearboy, &gearboypage_screen, NULL},
#endif
		{"books", &icon_menu_books, NULL, ebookpage_open},
		{"file_explorer", &icon_menu_file_explorer, NULL, filespage_open},
		{"flappy_bird", &icon_menu_flappy_bird, NULL, flappybird_open},
		{"read_along", &icon_menu_books, NULL, readalong_open},
		{"metronome", &icon_menu_metronome, &metronomepage_screen, NULL},
	};
	for (size_t i = 0; i < sizeof(known) / sizeof(known[0]); i++) {
		if (strcmp(known[i].label, tag) == 0) {
			return &known[i];
		}
	}
	return NULL;
}

// The card's menu.txt as one comma-separated line in `out`; false when there
// is no such file or nothing in it.
static bool card_menu(const gui_config_t *cfg, char *out, size_t size) {
	if (!cfg || !cfg->sd_root_path || !cfg->sd_root_path[0]) {
		return false;
	}
	char path[600];
	snprintf(path, sizeof(path), "%s/" MENU_CARD_FILE, cfg->sd_root_path);
	FILE *f = fopen(path, "r");
	if (!f) {
		return false;
	}
	size_t n = fread(out, 1, size - 1, f);
	fclose(f);
	out[n] = '\0';
	bool any = false;
	for (char *p = out; *p; p++) {
		if (*p == '\n' || *p == '\r' || *p == ';') {
			*p = ',';
		} else if (*p != ',' && *p != ' ' && *p != '\t') {
			any = true;
		}
	}
	return any;
}

// Fills `entries` from a list of tags; returns how many, 0 for "the full menu".
// `settings_listed` says whether the list named Settings itself.
static int chosen_entries(const char *list, grid_entry_t *entries, int max, bool *settings_listed) {
	char buf[512];
	snprintf(buf, sizeof(buf), "%s", list ? list : "");

	int count = 0;
	bool has_settings = false;
	char *save = NULL;
	for (char *tok = strtok_r(buf, ",", &save); tok; tok = strtok_r(NULL, ",", &save)) {
		while (*tok == ' ' || *tok == '\t') {
			tok++;
		}
		char *end = tok + strlen(tok);
		while (end > tok && (end[-1] == ' ' || end[-1] == '\t')) {
			*--end = '\0';
		}
		for (char *p = tok; *p; p++) {
			if (*p >= 'A' && *p <= 'Z') {
				*p += 'a' - 'A';
			} else if (*p == ' ' || *p == '-') {
				*p = '_';
			}
		}
		if (strcmp(tok, "full") == 0) {
			return 0;
		}
		const grid_entry_t *e = known_entry(tok);
		if (!e) {
			if (tok[0]) {
				printf("main menu: no tile called \"%s\", skipped\n", tok);
			}
			continue;
		}
		bool dup = false;
		for (int i = 0; i < count; i++) {
			dup = dup || entries[i].label == e->label;
		}
		if (dup || count >= max - 1) {
			continue;
		}
		if (strcmp(e->label, "music") == 0 && count > 0) {
			memmove(&entries[1], &entries[0], sizeof(entries[0]) * (size_t)count);
			entries[0] = *e;
		} else {
			entries[count] = *e;
		}
		count++;
		has_settings = has_settings || strcmp(e->label, "settings") == 0;
	}
	*settings_listed = has_settings;
	return count;
}

// ---------------------------------------------------------------------------
// Settings for the grown-ups
// ---------------------------------------------------------------------------

// The strip under the grid the word lives in.
#define SETTINGS_WORD_HEIGHT 36
// LVGL sends LONG_PRESSED after its long-press time (400 ms by default) and
// LONG_PRESSED_REPEAT every 100 ms after that: six repeats is about a second.
#define SETTINGS_WORD_HOLD_REPEATS 6

static int settings_word_held;

static void settings_word_cb(lv_event_t *e) {
	switch (lv_event_get_code(e)) {
	case LV_EVENT_PRESSED:
		settings_word_held = 0;
		break;
	case LV_EVENT_LONG_PRESSED_REPEAT:
		if (++settings_word_held == SETTINGS_WORD_HOLD_REPEATS) {
			switch_screen(settings_screen);
		}
		break;
	case LV_EVENT_SHORT_CLICKED:
		toast_plain("Hold to open Settings");
		break;
	default:
		break;
	}
}

// A small dim "Settings" under the grid, opened by holding it. The grid gives
// up the strip the word sits in, so the tiles never run under it.
static void settings_word(lv_obj_t *grid) {
	gridpage_set_bottom_inset(grid, SETTINGS_WORD_HEIGHT);
	lv_obj_t *word = lv_label_create(main_menu_screen);
	lv_label_set_text(word, tr("settings"));
	lv_obj_add_style(word, &theme_style_text_dim, 0);
	lv_obj_set_style_text_font(word, &font_ui_14, 0);
	lv_obj_align(word, LV_ALIGN_BOTTOM_MID, 0, -(SETTINGS_WORD_HEIGHT / 2 - 7));
	lv_obj_set_clickable(word, true);
	lv_obj_set_ext_click_area(word, 14);
	lv_obj_add_event_cb(word, settings_word_cb, LV_EVENT_ALL, NULL);
}

void main_menu_init(gui_config_t *cfg) {
	// Music and Audiobooks both open with the card out or at a computer, and
	// say so on their own page.
	const grid_entry_t full[] = {
		{"music", &icon_menu_music, &music_screen},
		{"streaming", &icon_menu_streaming, &streaming_screen},
		{"wireless", &icon_menu_wireless, &wireless_screen},
		{"audiobooks", &icon_menu_audiobooks, &audiobooks_screen},
		// The door to the More page, which holds the DAC and anything else
		// that does not fit. The main menu has exactly six tiles, and one of
		// them has to be able to keep growing.
		{"more", &icon_menu_more, &morepage_screen},
		{"settings", &icon_menu_settings, &settings_screen},
	};

	char from_card[512];
	if (card_menu(cfg, from_card, sizeof(from_card))) {
		if (strcmp(from_card, config_get("ui", "menu", "")) != 0) {
			config_set("ui", "menu", from_card);
			config_save();
		}
	}

	grid_entry_t chosen[MENU_MAX];
	bool settings_listed = false;
	int count = chosen_entries(config_get("ui", "menu", SONIX_MENU_DEFAULT), chosen, MENU_MAX, &settings_listed);
	const grid_entry_t *entries = count ? chosen : full;
	if (!count) {
		count = (int)(sizeof(full) / sizeof(full[0]));
		settings_listed = true; // the full menu has its tile
	}

	// Two columns by three rows whatever the count, so a tile is the size it
	// has on every other page; a longer list scrolls.
	lv_obj_t *grid = gridpage_build(main_menu_screen, cfg, entries, count, 2, 3, false);
	if (count > 6) {
		gridpage_set_scrolling(grid);
	}
	// In the Artwork tile style Music, the first tile, takes the top of the
	// page and the others share the rows under it.
	gridpage_set_art_layout(grid, GRID_ART_HERO);
	if (!settings_listed) {
		settings_word(grid);
	}
}
