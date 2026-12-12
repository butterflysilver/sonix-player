#include "readalong.h"

#include <dirent.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "src/gui/fonts/fonts.h"
#include "src/gui/nowplaying/cover.h"
#include "src/gui/shell/icons.h"
#include "src/gui/shell/settingsrow.h"
#include "src/gui/shell/spinner.h"
#include "src/gui/shell/switcher.h"
#include "src/gui/shell/theme.h"
#include "src/system/audio/audio.h"
#include "src/system/core/lang.h"
#include "src/system/playback/device_state.h"

lv_obj_t *readalong_shelf_screen;
lv_obj_t *readalong_screen;

static gui_config_t *g_cfg;

#define BOOKS_MAX 64
#define PAGES_MAX 64
#define SHELF_COLUMNS 2
#define SHELF_GAP 12
#define FOLDER "ReadAlong"
// How often the reader looks at where the story has got to.
#define TICK_MS 200

// ---------------------------------------------------------------------------
// The shelf
// ---------------------------------------------------------------------------

typedef struct {
	char name[128];
	lv_obj_t *tile, *image;
	cover_image_t cover;
	bool cover_shown;
} book_t;

static book_t books[BOOKS_MAX];
static int book_count;
static lv_obj_t *shelf_grid, *shelf_empty;
static int tile_w;
static unsigned shelf_generation; // covers decoded for a shelf no longer wanted are dropped

static void book_dir(const book_t *b, char *out, size_t size) {
	snprintf(out, size, "%s/" FOLDER "/%.127s", g_cfg->sd_root_path ? g_cfg->sd_root_path : "", b->name);
}

static bool file_exists(const char *path) {
	struct stat st;
	return stat(path, &st) == 0;
}

// The picture that stands for the book: cover.jpg, else its first page.
static void cover_path(const book_t *b, char *out, size_t size) {
	char dir[600];
	book_dir(b, dir, sizeof(dir));
	snprintf(out, size, "%s/cover.jpg", dir);
	if (!file_exists(out)) {
		snprintf(out, size, "%s/pages/01.jpg", dir);
	}
}

static int compare_books(const void *a, const void *b) { return strcasecmp(((const book_t *)a)->name, ((const book_t *)b)->name); }

static void scan_shelf(void) {
	book_count = 0;
	char dir[600];
	snprintf(dir, sizeof(dir), "%s/" FOLDER, g_cfg->sd_root_path ? g_cfg->sd_root_path : "");
	DIR *d = opendir(dir);
	if (!d) {
		return;
	}
	struct dirent *de;
	while ((de = readdir(d)) != NULL && book_count < BOOKS_MAX) {
		if (de->d_name[0] == '.') {
			continue;
		}
		char pages[1000];
		snprintf(pages, sizeof(pages), "%s/%.127s/pages", dir, de->d_name);
		struct stat st;
		if (stat(pages, &st) != 0 || !S_ISDIR(st.st_mode)) {
			continue;
		}
		book_t *b = &books[book_count++];
		memset(b, 0, sizeof(*b));
		snprintf(b->name, sizeof(b->name), "%.127s", de->d_name);
	}
	closedir(d);
	qsort(books, (size_t)book_count, sizeof(books[0]), compare_books);
}

static void shelf_free(void) {
	shelf_generation++;
	for (int i = 0; i < book_count; i++) {
		if (books[i].cover_shown) {
			lv_image_set_src(books[i].image, NULL);
		}
		cover_free(&books[i].cover);
		books[i].cover_shown = false;
	}
	lv_obj_clean(shelf_grid);
	book_count = 0;
}

typedef struct {
	unsigned generation;
	int index;
	char path[700];
	cover_image_t image;
	bool ok;
} cover_job_t;

static void cover_arrived(void *user) {
	cover_job_t *job = user;
	if (job->generation != shelf_generation || job->index >= book_count || !job->ok) {
		cover_free(&job->image);
		free(job);
		return;
	}
	book_t *b = &books[job->index];
	b->cover = job->image;
	lv_image_set_src(b->image, &b->cover.dsc);
	lv_obj_set_hidden(b->image, false);
	b->cover_shown = true;
	free(job);
}

// One thread decodes every cover in turn, so the shelf is up at once and the
// pictures fill in; a 480-pixel JPEG is a fraction of a second each.
static void *covers_worker(void *arg) {
	(void)arg;
	unsigned generation = shelf_generation;
	for (int i = 0; i < book_count && generation == shelf_generation; i++) {
		cover_job_t *job = calloc(1, sizeof(*job));
		if (!job) {
			break;
		}
		job->generation = generation;
		job->index = i;
		cover_path(&books[i], job->path, sizeof(job->path));
		job->ok = cover_load_image_file(job->path, tile_w, tile_w, COVER_FIT_CONTAIN, &job->image);
		if (!gui_post(cover_arrived, job)) {
			cover_free(&job->image);
			free(job);
			break;
		}
	}
	return NULL;
}

static void open_book(int index);

static void tile_cb(lv_event_t *e) {
	if (switcher_back_drag_active()) {
		return;
	}
	open_book((int)(intptr_t)lv_event_get_user_data(e));
}

static void build_shelf(void) {
	for (int i = 0; i < book_count; i++) {
		book_t *b = &books[i];
		lv_obj_t *tile = lv_obj_create(shelf_grid);
		lv_obj_remove_style_all(tile);
		lv_obj_set_size(tile, tile_w, tile_w + 40);
		lv_obj_set_scrollable(tile, false);
		lv_obj_set_clickable(tile, true);
		lv_obj_set_event_bubble(tile, true);
		lv_obj_set_flex_flow(tile, LV_FLEX_FLOW_COLUMN);
		lv_obj_set_style_pad_row(tile, 6, 0);
		lv_obj_add_event_cb(tile, tile_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);

		lv_obj_t *plate = lv_obj_create(tile);
		lv_obj_remove_style_all(plate);
		lv_obj_set_size(plate, tile_w, tile_w);
		lv_obj_add_style(plate, &theme_style_card, 0);
		lv_obj_set_style_radius(plate, 12, 0);
		lv_obj_set_style_border_width(plate, 0, 0);
		lv_obj_set_style_shadow_width(plate, 0, 0);
		lv_obj_set_scrollable(plate, false);
		lv_obj_set_event_bubble(plate, true);

		lv_obj_t *glyph = lv_image_create(plate);
		lv_image_set_src(glyph, &icon_menu_books);
		lv_obj_center(glyph);
		lv_obj_set_style_image_opa(glyph, LV_OPA_50, 0);
		lv_obj_set_event_bubble(glyph, true);

		b->image = lv_image_create(plate);
		lv_obj_center(b->image);
		lv_obj_set_hidden(b->image, true);
		lv_obj_set_event_bubble(b->image, true);

		lv_obj_t *label = lv_label_create(tile);
		lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
		lv_obj_set_width(label, tile_w);
		lv_label_set_text(label, b->name);
		lv_obj_add_style(label, &theme_style_text, 0);
		lv_obj_set_style_text_font(label, &font_ui_18, 0);
		lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
		lv_obj_set_event_bubble(label, true);
		b->tile = tile;
	}
	lv_obj_set_hidden(shelf_empty, book_count > 0);
	if (book_count > 0) {
		pthread_t thread;
		if (pthread_create(&thread, NULL, covers_worker, NULL) == 0) {
			pthread_detach(thread);
		}
	}
}

static void shelf_loaded_cb(lv_event_t *e) {
	(void)e;
	shelf_free();
	scan_shelf();
	build_shelf();
}

static void shelf_unloaded_cb(lv_event_t *e) {
	(void)e;
	shelf_free();
}

void readalong_open(void) { switch_screen(readalong_shelf_screen); }

// ---------------------------------------------------------------------------
// The reader
// ---------------------------------------------------------------------------

static lv_obj_t *page_image, *page_busy, *counter, *bar, *big_glyph, *end_label;
static lv_obj_t *play_icon; // the picture on the big middle button: play or pause
static int page_box; // the page is square, the screen's width across

// The band under the square page holds three buttons a small child can hit:
// back a page, play/pause, on a page. Sizes are for the 480-wide panel and
// shrink with it.
#define BUTTON_HEIGHT 136
#define BUTTON_GAP 15
#define BUTTON_EDGE 20 // keeps the left button off the back-swipe edge
#define ICON_SCALE 512 // the 42/48 px icons drawn at twice their size
// Under them a wide Back row: the top-left chevron, big enough for a child.
#define BACK_HEIGHT 64
#define ROW_GAP 10
#define BAR_PAD 12

static char book_path[600];
static char story_file[700];
static int page_count;				// pages, the cover not counted
static double page_start[PAGES_MAX + 1]; // index 0 = the cover, from the beginning; < 0 = no time
static int shown;					// which picture is up: 0 the cover, 1.. the pages
static bool started, ended;
static lv_timer_t *tick;
static unsigned page_generation;

// Two decoded pictures: the one up, and the next one made ready while the
// story is still on this page, so the turn is instant.
typedef struct {
	int page;
	cover_image_t image;
	bool ready;
} page_slot_t;
static page_slot_t slots[2];

static void slot_free(page_slot_t *s) {
	if (s->ready) {
		cover_free(&s->image);
	}
	s->ready = false;
	s->page = -1;
}

static void page_path(int page, char *out, size_t size) {
	if (page == 0) {
		snprintf(out, size, "%s/cover.jpg", book_path);
		if (!file_exists(out)) {
			snprintf(out, size, "%s/pages/01.jpg", book_path);
		}
	} else {
		snprintf(out, size, "%s/pages/%02d.jpg", book_path, page);
	}
}

typedef struct {
	unsigned generation;
	int page;
	int slot;
	char path[700];
	cover_image_t image;
	bool ok;
} page_job_t;

static void show_slot(int si);

static void page_arrived(void *user) {
	page_job_t *job = user;
	if (job->generation != page_generation || !job->ok) {
		cover_free(&job->image);
		free(job);
		return;
	}
	page_slot_t *s = &slots[job->slot];
	slot_free(s);
	s->image = job->image;
	s->page = job->page;
	s->ready = true;
	if (job->page == shown) {
		show_slot(job->slot);
	}
	free(job);
}

static void *page_worker(void *arg) {
	page_job_t *job = arg;
	job->ok = cover_load_image_file(job->path, page_box, page_box, COVER_FIT_CONTAIN, &job->image);
	if (!gui_post(page_arrived, job)) {
		cover_free(&job->image);
		free(job);
	}
	return NULL;
}

static void decode_into(int si, int page) {
	page_job_t *job = calloc(1, sizeof(*job));
	if (!job) {
		return;
	}
	job->generation = page_generation;
	job->page = page;
	job->slot = si;
	page_path(page, job->path, sizeof(job->path));
	pthread_t thread;
	if (pthread_create(&thread, NULL, page_worker, job) != 0) {
		free(job);
		return;
	}
	pthread_detach(thread);
}

static void show_slot(int si) {
	lv_image_set_src(page_image, &slots[si].image.dsc);
	lv_obj_set_hidden(page_image, false);
	lv_obj_set_hidden(page_busy, true);
}

static void counter_refresh(void) {
	if (shown == 0) {
		lv_label_set_text(counter, "");
	} else {
		lv_label_set_text_fmt(counter, "%d / %d", shown, page_count);
	}
}

// Puts page `page` up (0 = the cover): from the slot that has it, or after a
// decode. Then gets the page after it ready.
static void show_page(int page) {
	if (page < 0 || page > page_count) {
		return;
	}
	shown = page;
	counter_refresh();
	int have = -1;
	for (int i = 0; i < 2; i++) {
		if (slots[i].ready && slots[i].page == page) {
			have = i;
		}
	}
	if (have >= 0) {
		show_slot(have);
	} else {
		lv_obj_set_hidden(page_image, true);
		lv_obj_set_hidden(page_busy, false);
		// Into the slot that is not holding the next page, which may still be wanted.
		int si = (slots[0].ready && slots[0].page == page + 1) ? 1 : 0;
		slot_free(&slots[si]);
		decode_into(si, page);
		have = si;
	}
	int next = page + 1;
	if (next <= page_count) {
		int other = 1 - have;
		if (!(slots[other].ready && slots[other].page == next)) {
			slot_free(&slots[other]);
			decode_into(other, next);
		}
	}
}

static void glyph_refresh(void) {
	audio_status_t st = audio_get_status();
	bool playing = started && !ended && st == AUDIO_STATUS_PLAYING;
	bool paused = started && !ended && !playing;
	lv_obj_set_hidden(big_glyph, !paused);
	lv_obj_set_hidden(end_label, !ended);
	lv_image_set_src(play_icon, playing ? &icon_pause_large : &icon_play_large);
}

// Where the story is, as a page: the last page whose second has passed.
static int page_at(double secs) {
	int p = 0;
	for (int i = 1; i <= page_count; i++) {
		if (page_start[i] >= 0 && secs >= page_start[i]) {
			p = i;
		}
	}
	return p;
}

static void tick_cb(lv_timer_t *t) {
	(void)t;
	double cur = 0, total = 0;
	audio_get_progress(&cur, &total);
	audio_status_t st = audio_get_status();
	if (started && !ended) {
		if (st == AUDIO_STATUS_PLAYING) {
			int p = page_at(cur);
			if (p > shown) {
				show_page(p);
			}
		} else if (st == AUDIO_STATUS_STOPPED && total > 0 && cur >= total - 1.0) {
			ended = true;
		} else if (st == AUDIO_STATUS_STOPPED && cur <= 0.0 && total <= 0.0) {
			// Something else took the output (a track started from the control
			// centre): the book is no longer playing.
			ended = true;
		}
	}
	if (total > 0) {
		lv_bar_set_value(bar, (int32_t)(cur * 1000 / total), LV_ANIM_OFF);
	}
	glyph_refresh();
}

static void start_story(double at) {
	ended = false;
	started = true;
	device_state_play_file_at(story_file, at);
}

// The page's seconds, for a page turned by hand: a page with no line in
// pages.txt keeps the story where it is.
static void turn_to(int page) {
	if (page < 0 || page > page_count) {
		return;
	}
	show_page(page);
	if (!started) {
		return;
	}
	if (page_start[page] >= 0) {
		if (ended) {
			start_story(page_start[page]);
		} else {
			audio_seek(page_start[page]);
		}
	}
}

// Play or pause: the big middle button, and a tap anywhere on the picture.
static void play_pause(void) {
	audio_status_t st = audio_get_status();
	if (!started || ended || st == AUDIO_STATUS_STOPPED) {
		// Not yet started, finished, or stopped from outside (the control
		// centre, a track that failed): the story starts again at this page.
		start_story(page_start[shown] > 0 ? page_start[shown] : 0);
	} else if (st == AUDIO_STATUS_PLAYING) {
		audio_pause();
	} else {
		audio_resume();
	}
	glyph_refresh();
}

static void tap_cb(lv_event_t *e) {
	(void)e;
	if (switcher_back_drag_active()) {
		return;
	}
	play_pause();
}

static void play_button_cb(lv_event_t *e) {
	(void)e;
	play_pause();
}

static void prev_page_cb(lv_event_t *e) {
	(void)e;
	turn_to(shown - 1);
	glyph_refresh();
}

static void next_page_cb(lv_event_t *e) {
	(void)e;
	turn_to(shown + 1);
	glyph_refresh();
}

// The wide Back row does what the chevron in the corner does.
static void back_row_cb(lv_event_t *e) {
	(void)e;
	back_btn_cb(NULL);
}

// One big rounded button in the band under the page, with a doubled icon.
static lv_obj_t *big_button(lv_obj_t *parent, int x, int w, int h, const lv_image_dsc_t *icon,
							bool accent, lv_event_cb_t cb, lv_obj_t **icon_out) {
	lv_obj_t *btn = lv_btn_create(parent);
	lv_obj_set_size(btn, w, h);
	lv_obj_set_pos(btn, x, 0);
	lv_obj_add_style(btn, accent ? &theme_style_accent_bg : &theme_style_card, 0);
	if (accent) {
		lv_obj_set_style_bg_opa(btn, LV_OPA_60, LV_STATE_PRESSED); // the blue stays, dimmer
	} else {
		lv_obj_add_style(btn, &theme_style_card_pressed, LV_STATE_PRESSED);
	}
	lv_obj_set_style_radius(btn, 28, 0);
	lv_obj_set_style_border_width(btn, 0, 0);
	lv_obj_set_style_shadow_width(btn, 0, 0);
	lv_obj_set_style_pad_all(btn, 0, 0);
	lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, NULL);
	lv_obj_t *img = lv_image_create(btn);
	lv_image_set_src(img, icon);
	lv_obj_add_style(img, &theme_style_icon, 0);
	lv_image_set_scale(img, ICON_SCALE);
	lv_obj_center(img);
	lv_obj_set_event_bubble(img, true);
	if (icon_out) {
		*icon_out = img;
	}
	return btn;
}

// pages.txt: "page seconds" per line, in any order; blank and '#' lines skipped.
static void read_times(void) {
	for (int i = 0; i <= PAGES_MAX; i++) {
		page_start[i] = -1;
	}
	page_start[0] = 0;
	char path[700];
	snprintf(path, sizeof(path), "%s/pages.txt", book_path);
	FILE *f = fopen(path, "r");
	if (!f) {
		return;
	}
	char line[128];
	while (fgets(line, sizeof(line), f)) {
		int page;
		double secs;
		if (line[0] == '#' || sscanf(line, "%d %lf", &page, &secs) != 2) {
			continue;
		}
		if (page >= 1 && page <= page_count && secs >= 0) {
			page_start[page] = secs;
		}
	}
	fclose(f);
}

static void count_pages(void) {
	page_count = 0;
	for (int i = 1; i <= PAGES_MAX; i++) {
		char path[700];
		snprintf(path, sizeof(path), "%s/pages/%02d.jpg", book_path, i);
		if (!file_exists(path)) {
			break;
		}
		page_count = i;
	}
}

// story.<ext>: the first audio file of that name the folder has.
static bool find_story(void) {
	static const char *const exts[] = {"mp3", "m4a", "m4b", "aac", "ogg", "opus", "flac", "wav", "mp4"};
	for (size_t i = 0; i < sizeof(exts) / sizeof(exts[0]); i++) {
		snprintf(story_file, sizeof(story_file), "%s/story.%s", book_path, exts[i]);
		if (file_exists(story_file)) {
			return true;
		}
	}
	story_file[0] = '\0';
	return false;
}

static void open_book(int index) {
	if (index < 0 || index >= book_count) {
		return;
	}
	book_dir(&books[index], book_path, sizeof(book_path));
	count_pages();
	read_times();
	find_story();
	started = false;
	ended = false;
	page_generation++;
	slot_free(&slots[0]);
	slot_free(&slots[1]);
	lv_bar_set_value(bar, 0, LV_ANIM_OFF);
	switch_screen(readalong_screen);
	show_page(0);
	// The story starts by itself: a child taps the book and listens.
	if (story_file[0]) {
		start_story(0);
	}
	glyph_refresh();
}

static void reader_loaded_cb(lv_event_t *e) {
	(void)e;
	if (!tick) {
		tick = lv_timer_create(tick_cb, TICK_MS, NULL);
	}
}

// Leaving stops the story and lets the pictures go.
static void reader_unloaded_cb(lv_event_t *e) {
	(void)e;
	if (tick) {
		lv_timer_delete(tick);
		tick = NULL;
	}
	if (started && !ended) {
		audio_stop();
	}
	started = false;
	page_generation++;
	lv_image_set_src(page_image, NULL);
	slot_free(&slots[0]);
	slot_free(&slots[1]);
}

void readalong_init(gui_config_t *cfg) {
	g_cfg = cfg;

	// The shelf.
	lv_obj_add_style(readalong_shelf_screen, &theme_style_screen, 0);
	lv_obj_t *title = settingsrow_title(readalong_shelf_screen, cfg, tr("read_along"));
	settingsrow_title_corner_slots(title, cfg, 0);
	int top = settingsrow_content_top(cfg);
	int width = (int)cfg->screen_width - 2 * cfg->padding;
	tile_w = (width - (SHELF_COLUMNS - 1) * SHELF_GAP) / SHELF_COLUMNS;

	shelf_grid = lv_obj_create(readalong_shelf_screen);
	lv_obj_remove_style_all(shelf_grid);
	lv_obj_set_size(shelf_grid, cfg->screen_width, cfg->screen_height - top);
	lv_obj_align(shelf_grid, LV_ALIGN_TOP_LEFT, 0, top);
	lv_obj_set_style_pad_all(shelf_grid, cfg->padding, 0);
	lv_obj_set_style_pad_gap(shelf_grid, SHELF_GAP, 0);
	lv_obj_set_flex_flow(shelf_grid, LV_FLEX_FLOW_ROW_WRAP);
	lv_obj_set_flex_align(shelf_grid, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
	lv_obj_set_scroll_dir(shelf_grid, LV_DIR_VER);

	shelf_empty = lv_label_create(readalong_shelf_screen);
	lv_label_set_text(shelf_empty, tr("readalong_empty"));
	lv_label_set_long_mode(shelf_empty, LV_LABEL_LONG_WRAP);
	lv_obj_set_width(shelf_empty, width);
	lv_obj_set_style_text_align(shelf_empty, LV_TEXT_ALIGN_CENTER, 0);
	lv_obj_add_style(shelf_empty, &theme_style_text_dim, 0);
	lv_obj_set_style_text_font(shelf_empty, &font_ui_22, 0);
	lv_obj_center(shelf_empty);
	lv_obj_set_hidden(shelf_empty, true);

	lv_obj_add_event_cb(readalong_shelf_screen, shelf_loaded_cb, LV_EVENT_SCREEN_LOADED, NULL);
	lv_obj_add_event_cb(readalong_shelf_screen, shelf_unloaded_cb, LV_EVENT_SCREEN_UNLOADED, NULL);
	switcher_attach_back_gesture(readalong_shelf_screen);

	// The reader: the square page across the top (a tap on it pauses and
	// resumes), then the counter, the three big buttons and the bar.
	lv_obj_add_style(readalong_screen, &theme_style_screen, 0);
	page_box = (int)cfg->screen_width;
	int page_top = cfg->top_bar_height;

	lv_obj_t *area = lv_obj_create(readalong_screen);
	lv_obj_remove_style_all(area);
	lv_obj_set_size(area, cfg->screen_width, cfg->screen_height - page_top);
	lv_obj_align(area, LV_ALIGN_TOP_LEFT, 0, page_top);
	lv_obj_set_scrollable(area, false);
	lv_obj_set_clickable(area, true);
	lv_obj_set_event_bubble(area, true);
	lv_obj_add_event_cb(area, tap_cb, LV_EVENT_SHORT_CLICKED, NULL);

	page_image = lv_image_create(area);
	lv_obj_set_size(page_image, page_box, page_box);
	lv_image_set_inner_align(page_image, LV_IMAGE_ALIGN_CENTER);
	lv_obj_align(page_image, LV_ALIGN_TOP_MID, 0, 0);
	lv_obj_set_event_bubble(page_image, true);
	lv_obj_set_hidden(page_image, true);

	page_busy = spinner_create(area, &icon_loader_big);
	lv_obj_align(page_busy, LV_ALIGN_TOP_MID, 0, page_box / 2 - 24);
	lv_obj_set_hidden(page_busy, true);

	// The band under the page: counter, then the three buttons, then the bar.
	int below = (int)cfg->screen_height - page_top - page_box;
	counter = lv_label_create(area);
	lv_label_set_text(counter, "");
	lv_obj_add_style(counter, &theme_style_text_dim, 0);
	lv_obj_set_style_text_font(counter, &font_ui_22, 0);
	lv_obj_align(counter, LV_ALIGN_TOP_MID, 0, page_box + 2);
	lv_obj_set_event_bubble(counter, true);

	// Under the counter: the page row, the Back row, the bar.
	int btn_h = below - 30 - ROW_GAP - BACK_HEIGHT - 8 - 6 - BAR_PAD;
	if (btn_h > BUTTON_HEIGHT) {
		btn_h = BUTTON_HEIGHT;
	}
	int inner = (int)cfg->screen_width - 2 * BUTTON_EDGE - 2 * BUTTON_GAP;
	int side_w = inner * 3 / 10; // back and on
	int mid_w = inner - 2 * side_w; // play, the widest
	lv_obj_t *row = lv_obj_create(area);
	lv_obj_remove_style_all(row);
	lv_obj_set_size(row, cfg->screen_width, btn_h);
	lv_obj_align(row, LV_ALIGN_TOP_LEFT, 0, page_box + 30);
	lv_obj_set_scrollable(row, false);
	lv_obj_set_clickable(row, false);
	int x = BUTTON_EDGE;
	big_button(row, x, side_w, btn_h, &icon_skip_back_large, false, prev_page_cb, NULL);
	x += side_w + BUTTON_GAP;
	big_button(row, x, mid_w, btn_h, &icon_play_large, true, play_button_cb, &play_icon);
	x += mid_w + BUTTON_GAP;
	big_button(row, x, side_w, btn_h, &icon_skip_forward_large, false, next_page_cb, NULL);

	lv_obj_t *back = lv_btn_create(area);
	lv_obj_set_size(back, cfg->screen_width - 2 * BUTTON_EDGE, BACK_HEIGHT);
	lv_obj_set_pos(back, BUTTON_EDGE, page_box + 30 + btn_h + ROW_GAP);
	lv_obj_add_style(back, &theme_style_card, 0);
	lv_obj_add_style(back, &theme_style_card_pressed, LV_STATE_PRESSED);
	lv_obj_set_style_radius(back, 20, 0);
	lv_obj_set_style_border_width(back, 0, 0);
	lv_obj_set_style_shadow_width(back, 0, 0);
	lv_obj_set_style_pad_all(back, 0, 0);
	lv_obj_set_style_pad_column(back, 10, 0);
	lv_obj_set_flex_flow(back, LV_FLEX_FLOW_ROW);
	lv_obj_set_flex_align(back, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
	lv_obj_add_event_cb(back, back_row_cb, LV_EVENT_CLICKED, NULL);
	lv_obj_t *back_icon = lv_image_create(back);
	lv_image_set_src(back_icon, &icon_chevron_left);
	lv_obj_add_style(back_icon, &theme_style_icon, 0);
	lv_obj_set_event_bubble(back_icon, true);
	lv_obj_t *back_label = lv_label_create(back);
	lv_label_set_text(back_label, tr("readalong_back"));
	lv_obj_add_style(back_label, &theme_style_text, 0);
	lv_obj_set_style_text_font(back_label, &font_ui_22, 0);
	lv_obj_set_event_bubble(back_label, true);

	bar = lv_bar_create(area);
	lv_obj_set_size(bar, width, 6);
	lv_bar_set_range(bar, 0, 1000);
	lv_bar_set_value(bar, 0, LV_ANIM_OFF);
	lv_obj_set_style_bg_opa(bar, LV_OPA_30, LV_PART_MAIN);
	lv_obj_set_style_bg_color(bar, theme()->text_secondary, LV_PART_MAIN);
	lv_obj_set_style_radius(bar, 3, LV_PART_MAIN);
	lv_obj_add_style(bar, &theme_style_accent_bg, LV_PART_INDICATOR);
	lv_obj_set_style_radius(bar, 3, LV_PART_INDICATOR);
	lv_obj_align(bar, LV_ALIGN_BOTTOM_MID, 0, -BAR_PAD);
	lv_obj_set_event_bubble(bar, true);

	big_glyph = lv_image_create(area);
	lv_image_set_src(big_glyph, &icon_play);
	lv_obj_add_style(big_glyph, &theme_style_icon, 0);
	lv_image_set_scale(big_glyph, 512);
	lv_obj_align(big_glyph, LV_ALIGN_TOP_MID, 0, page_box / 2 - 24);
	lv_obj_set_style_image_opa(big_glyph, LV_OPA_80, 0);
	lv_obj_set_event_bubble(big_glyph, true);
	lv_obj_set_hidden(big_glyph, true);

	end_label = lv_label_create(area);
	lv_label_set_text(end_label, tr("readalong_the_end"));
	lv_obj_add_style(end_label, &theme_style_text, 0);
	lv_obj_set_style_text_font(end_label, &font_ui_30_bold, 0);
	// Over the lower part of the picture, on a dark plate so it reads on any page.
	lv_obj_set_style_bg_color(end_label, lv_color_black(), 0);
	lv_obj_set_style_bg_opa(end_label, LV_OPA_70, 0);
	lv_obj_set_style_radius(end_label, 16, 0);
	lv_obj_set_style_pad_hor(end_label, 28, 0);
	lv_obj_set_style_pad_ver(end_label, 14, 0);
	lv_obj_align(end_label, LV_ALIGN_TOP_MID, 0, page_box - 100);
	lv_obj_set_event_bubble(end_label, true);
	lv_obj_set_hidden(end_label, true);

	lv_obj_add_event_cb(readalong_screen, reader_loaded_cb, LV_EVENT_SCREEN_LOADED, NULL);
	lv_obj_add_event_cb(readalong_screen, reader_unloaded_cb, LV_EVENT_SCREEN_UNLOADED, NULL);
	switcher_attach_back_gesture(readalong_screen);
	slots[0].page = slots[1].page = -1;
}
