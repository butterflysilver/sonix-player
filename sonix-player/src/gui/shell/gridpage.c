#include "gridpage.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lvgl/lvgl.h"
#include "lvgl/src/misc/cache/instance/lv_image_cache.h"

#include "src/gui/nowplaying/coverflow.h"
#include "src/gui/fonts/fonts.h"
#include "src/gui/nowplaying/player.h"
#include "src/gui/shell/pulldown.h"
#include "src/gui/shell/settingsrow.h"
#include "src/gui/shell/switcher.h"
#include "src/gui/shell/icons.h"
#include "src/gui/shell/theme.h"
#include "src/system/core/config.h"
#include "src/system/core/lang.h"
#include "src/system/core/respath.h"
#include "src/system/device/usb.h"
#include "src/system/image/stb_image_decl.h"

#define GRID_GAP 14
#define TILE_RADIUS 12 // Adwaita card radius

static void unavailable_cb(lv_event_t *e) {
	if (player_sheet_drag_active() || switcher_back_drag_active() || coverflow_drag_active() || pulldown_active()) {
		return; // this was a swipe across the tile, not a tap on it
	}

	const char *label = lv_event_get_user_data(e);
	char message[160];

	// tr() on the way in as well: what is stored on the tile is the tag, and
	// the message has to name the tile the way the tile does.
	lv_snprintf(message, sizeof(message), tr("grid_not_yet_available"), tr(label));
	gui_notify_popup(message);
}

static void action_cb(lv_event_t *e) {
	if (player_sheet_drag_active() || switcher_back_drag_active() || coverflow_drag_active() || pulldown_active()) {
		return; // a swipe, not a tap
	}

	void (*action)(void) = (void (*)(void))lv_event_get_user_data(e);
	action();
}

// The two children add_tile() puts on every tile, in the order it makes them.
#define TILE_ICON_CHILD 0
#define TILE_LABEL_CHILD 1

// What a tap on the tile does. False for a section that is not there yet,
// which the caller dims.
static bool hook_tile(lv_obj_t *tile, const grid_entry_t *entry) {
	if (entry->target) {
		lv_obj_add_event_cb(tile, switch_screen_cb, LV_EVENT_CLICKED, *entry->target);
		return true;
	}
	if (entry->action) {
		lv_obj_add_event_cb(tile, action_cb, LV_EVENT_CLICKED, (void *)entry->action);
		return true;
	}
	lv_obj_add_event_cb(tile, unavailable_cb, LV_EVENT_CLICKED, (void *)entry->label);
	return false;
}

static void add_tile(lv_obj_t *grid, const grid_entry_t *entry, int width, int height) {
	lv_obj_t *tile = lv_btn_create(grid);
	lv_obj_set_size(tile, width, height);
	lv_obj_add_style(tile, &theme_style_card, 0);
	lv_obj_add_style(tile, &theme_style_card_pressed, LV_STATE_PRESSED);
	lv_obj_set_style_radius(tile, TILE_RADIUS, 0);
	lv_obj_set_style_shadow_width(tile, 0, 0);
	lv_obj_set_style_pad_all(tile, 8, 0);

	// Presses bubble up to the grid so a swipe can start on a tile: the whole
	// page has to be draggable, not just the gaps between the tiles.
	lv_obj_set_event_bubble(tile, true);

	lv_obj_set_flex_flow(tile, LV_FLEX_FLOW_COLUMN);
	lv_obj_set_flex_align(tile, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
	lv_obj_set_style_pad_gap(tile, 8, 0);
	lv_obj_set_scrollable(tile, false);

	// The tile artwork keeps its own colours, so unlike the interface glyphs it
	// is not run through the theme's recolour.
	lv_obj_t *icon = lv_image_create(tile);
	lv_image_set_src(icon, entry->icon);

	// The caption wraps rather than running out of the tile: a translated label
	// such as "Album-Interpreten" does not fit on one line. Centred, because a
	// tile is read as a block under its picture.
	lv_obj_t *label = lv_label_create(tile);
	lv_label_set_text(label, tr(entry->label));
	lv_obj_add_style(label, &theme_style_text, 0);
	lv_obj_set_style_text_font(label, &font_ui_24_bold, 0);
	lv_obj_set_width(label, lv_pct(100));
	lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);

	if (!hook_tile(tile, entry)) {
		lv_obj_set_style_opa(icon, LV_OPA_40, 0);
		lv_obj_add_style(label, &theme_style_text_dim, 0);
	}
}

// ---------------------------------------------------------------------------
// The Artwork tile style
//
// Every tile is a picture -- by default a cat on a pair of blobs, from
// usr/resource/sonix/gui/tiles/<tag>.png -- with its caption drawn over it in
// the interface's language. A picture of the user's own in a Tiles folder at
// the root of the card, named after the tile's tag, takes the built-in one's
// place (Tiles/music.png, Tiles/artists.jpg...).
//
// The pictures are decoded the first time their page is shown, not at
// startup, shrunk to the tile and laid onto the page's background, so what
// stays in memory is one RGB565 bitmap per tile at the size it is drawn. A
// theme change lays the pages out again, since the background is in them.
// ---------------------------------------------------------------------------

#define MAX_GRIDS 16
#define ART_DIR SONIX_RESOURCE_DIR "/gui/tiles"
#define ART_CARD_FOLDER "Tiles"
// Past these the file is not read: a tile is 450 pixels across at most.
#define ART_FILE_MAX_BYTES (8 * 1024 * 1024)
#define ART_MAX_SIDE 4096
// The caption's shadow, the cats' own ink.
#define ART_SHADOW_COLOR lv_color_make(28, 27, 34)
#define ART_SHADOW_OFFSET 3
// The part of the page the main menu's first tile takes, in percent.
#define HERO_SHARE 42

typedef enum { ART_TILE_SQUARE, ART_TILE_WIDE, ART_TILE_HERO, ART_TILE_BANNER } art_tile_kind_t;

typedef struct {
	lv_image_dsc_t dsc;
	uint16_t *pixels; // RGB565, owned here; NULL with no picture
} tile_art_t;

typedef struct {
	lv_obj_t *grid;
	gui_config_t *cfg;
	grid_entry_t *entries; // a copy: callers pass arrays on their stack
	int count, columns, rows;
	bool clear_corner_buttons;
	bool scrolls; // the page asked for gridpage_set_scrolling()
	int bottom_inset; // pixels under the grid kept clear of tiles
	grid_art_layout_t layout;
	tile_art_t *art;   // one per entry once the pictures are in
	bool art_pending;  // laid out in Artwork, pictures not yet decoded
	bool load_hooked;  // the page's screen tells us when it is shown
} grid_rec_t;

static grid_rec_t grids[MAX_GRIDS];
static int grid_count;
static int artwork_style = -1; // -1: not read from the config yet

static void scrolling_on(lv_obj_t *grid);

static grid_rec_t *rec_find(lv_obj_t *grid, bool create) {
	for (int i = 0; i < grid_count; i++) {
		if (grids[i].grid == grid) {
			return &grids[i];
		}
	}
	if (!create || grid_count >= MAX_GRIDS) {
		return NULL;
	}
	grid_rec_t *rec = &grids[grid_count++];
	memset(rec, 0, sizeof(*rec));
	rec->grid = grid;
	rec->layout = GRID_ART_SQUARES;
	return rec;
}

bool gridpage_artwork(void) {
	if (artwork_style < 0) {
		artwork_style = config_get_int("ui", "tile_style", 0) != 0;
	}
	return artwork_style != 0;
}

static void art_free(grid_rec_t *rec) {
	if (!rec->art) {
		return;
	}
	for (int i = 0; i < rec->count; i++) {
		if (rec->art[i].pixels) {
			// LVGL's cache is keyed by the descriptor's address: without the
			// drop, the next picture at the same address would be the old one.
			lv_image_cache_drop(&rec->art[i].dsc);
			free(rec->art[i].pixels);
		}
	}
	free(rec->art);
	rec->art = NULL;
}

static uint8_t *read_file(const char *path, size_t *size) {
	FILE *f = fopen(path, "rb");
	if (!f) {
		return NULL;
	}
	uint8_t *data = NULL;
	if (fseek(f, 0, SEEK_END) == 0) {
		long n = ftell(f);
		if (n > 0 && n <= ART_FILE_MAX_BYTES && fseek(f, 0, SEEK_SET) == 0) {
			data = malloc((size_t)n);
			if (data && fread(data, 1, (size_t)n, f) != (size_t)n) {
				free(data);
				data = NULL;
			}
			*size = (size_t)n;
		}
	}
	fclose(f);
	return data;
}

static uint16_t pack565(int r, int g, int b) {
	return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

// The picture for `tag`, decoded, fitted inside box_w x box_h with its shape
// kept and laid onto `bg`. False with no picture, or one that will not decode.
static bool art_load(const char *tag, const char *card_root, int box_w, int box_h, lv_color_t bg, tile_art_t *out) {
	char paths[3][512];
	int n_paths = 0;
	if (card_root && card_root[0]) {
		snprintf(paths[n_paths++], sizeof(paths[0]), "%s/" ART_CARD_FOLDER "/%s.png", card_root, tag);
		snprintf(paths[n_paths++], sizeof(paths[0]), "%s/" ART_CARD_FOLDER "/%s.jpg", card_root, tag);
	}
	snprintf(paths[n_paths++], sizeof(paths[0]), ART_DIR "/%s.png", tag);

	uint8_t *rgba = NULL;
	int w = 0, h = 0;
	for (int i = 0; i < n_paths && !rgba; i++) {
		size_t size = 0;
		uint8_t *file = read_file(paths[i], &size);
		if (!file) {
			continue;
		}
		int channels = 0;
		if (stbi_info_from_memory(file, (int)size, &w, &h, &channels) && w > 0 && h > 0 && w <= ART_MAX_SIDE &&
			h <= ART_MAX_SIDE) {
			rgba = stbi_load_from_memory(file, (int)size, &w, &h, &channels, 4);
		}
		free(file);
		if (!rgba) {
			printf("gridpage: %s cannot be decoded\n", paths[i]);
		}
	}
	if (!rgba) {
		return false;
	}

	float scale = (float)box_w / (float)w;
	if ((float)box_h / (float)h < scale) {
		scale = (float)box_h / (float)h;
	}
	int ow = (int)((float)w * scale + 0.5f);
	int oh = (int)((float)h * scale + 0.5f);
	if (ow < 1) {
		ow = 1;
	}
	if (oh < 1) {
		oh = 1;
	}

	uint16_t *pixels = malloc((size_t)ow * (size_t)oh * sizeof(uint16_t));
	if (!pixels) {
		stbi_image_free(rgba);
		return false;
	}

	// Each output pixel is the average of the source pixels under it: a large
	// photo from the card shrinks without the shimmer of point sampling.
	// Enlarging takes the nearest pixel.
	int bg_r = bg.red, bg_g = bg.green, bg_b = bg.blue;
	for (int oy = 0; oy < oh; oy++) {
		int y0 = (int)((float)oy / scale);
		int y1 = (int)((float)(oy + 1) / scale);
		if (y1 <= y0) {
			y1 = y0 + 1;
		}
		if (y1 > h) {
			y1 = h;
		}
		if (y0 >= h) {
			y0 = h - 1;
		}
		for (int ox = 0; ox < ow; ox++) {
			int x0 = (int)((float)ox / scale);
			int x1 = (int)((float)(ox + 1) / scale);
			if (x1 <= x0) {
				x1 = x0 + 1;
			}
			if (x1 > w) {
				x1 = w;
			}
			if (x0 >= w) {
				x0 = w - 1;
			}
			// Alpha-weighted, so a transparent pixel's colour does not bleed
			// into the edge of the shape.
			uint32_t r = 0, g = 0, b = 0, a = 0, n = 0;
			for (int y = y0; y < y1; y++) {
				const uint8_t *px = rgba + ((size_t)y * (size_t)w + (size_t)x0) * 4;
				for (int x = x0; x < x1; x++, px += 4) {
					r += (uint32_t)px[0] * px[3];
					g += (uint32_t)px[1] * px[3];
					b += (uint32_t)px[2] * px[3];
					a += px[3];
					n++;
				}
			}
			int out_r = bg_r, out_g = bg_g, out_b = bg_b;
			if (a > 0) {
				int alpha = (int)(a / n);
				int sr = (int)(r / a), sg = (int)(g / a), sb = (int)(b / a);
				out_r = (sr * alpha + bg_r * (255 - alpha) + 127) / 255;
				out_g = (sg * alpha + bg_g * (255 - alpha) + 127) / 255;
				out_b = (sb * alpha + bg_b * (255 - alpha) + 127) / 255;
			}
			pixels[(size_t)oy * (size_t)ow + (size_t)ox] = pack565(out_r, out_g, out_b);
		}
	}
	stbi_image_free(rgba);

	memset(&out->dsc, 0, sizeof(out->dsc));
	out->pixels = pixels;
	out->dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
	out->dsc.header.cf = LV_COLOR_FORMAT_RGB565;
	out->dsc.header.w = (uint32_t)ow;
	out->dsc.header.h = (uint32_t)oh;
	out->dsc.header.stride = (uint32_t)ow * 2;
	out->dsc.data_size = (uint32_t)ow * (uint32_t)oh * 2;
	out->dsc.data = (const uint8_t *)pixels;
	return true;
}

// The children an artwork tile is made of, in the order they are made.
#define ART_PICTURE_CHILD 0
#define ART_SHADOW_CHILD 1
#define ART_LABEL_CHILD 2

// Decodes the pictures of a grid laid out in Artwork and puts them on their
// tiles. A tile with no picture keeps its icon (see add_art_tile).
static void art_load_all(grid_rec_t *rec) {
	if (!rec->art_pending) {
		return;
	}
	rec->art_pending = false;
	art_free(rec);
	rec->art = calloc((size_t)rec->count, sizeof(tile_art_t));
	if (!rec->art) {
		return;
	}
	lv_color_t bg = theme()->screen_bg;
	int tiles = (int)lv_obj_get_child_count(rec->grid);
	for (int i = 0; i < rec->count && i < tiles; i++) {
		lv_obj_t *tile = lv_obj_get_child(rec->grid, i);
		lv_obj_t *picture = lv_obj_get_child(tile, ART_PICTURE_CHILD);
		// The sizes add_art_tile() gave it, which do not wait for a layout.
		int w = lv_obj_get_style_width(tile, 0);
		int h = lv_obj_get_style_height(tile, 0);
		if (art_load(rec->entries[i].label, rec->cfg ? rec->cfg->sd_root_path : NULL, w, h, bg, &rec->art[i])) {
			lv_obj_remove_style(picture, &theme_style_card, 0);
			lv_obj_set_size(picture, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
			lv_obj_set_style_bg_opa(picture, LV_OPA_TRANSP, 0);
			lv_obj_set_style_radius(picture, 0, 0);
			lv_obj_set_style_pad_all(picture, 0, 0);
			lv_image_set_inner_align(picture, LV_IMAGE_ALIGN_CENTER);
			lv_image_set_src(picture, &rec->art[i].dsc);
			lv_obj_center(picture);
		}
	}
}

static void screen_load_start_cb(lv_event_t *e) {
	lv_obj_t *screen = lv_event_get_target(e);
	for (int i = 0; i < grid_count; i++) {
		if (grids[i].art_pending && lv_obj_get_screen(grids[i].grid) == screen) {
			art_load_all(&grids[i]);
		}
	}
}

// The caption sizes, biggest first. A picture across the screen starts at the
// biggest, a square one at the second.
static const lv_font_t *const CAPTION_FONTS[] = {&font_ui_64_bold, &font_ui_36_bold, &font_ui_30_bold,
												 &font_ui_24_bold};
#define CAPTION_FONT_COUNT 4

static int caption_width(int tile_w, art_tile_kind_t kind) {
	// On a banner, between the cats on the picture's two ends.
	return kind == ART_TILE_BANNER ? tile_w * 7 / 10 : tile_w - 8;
}

// The index in CAPTION_FONTS of the biggest font `text` fits across `width` in.
static int caption_font(const char *text, int width, art_tile_kind_t kind) {
	int first = (kind == ART_TILE_HERO || kind == ART_TILE_BANNER) ? 0 : 1;
	for (int i = first; i < CAPTION_FONT_COUNT; i++) {
		lv_point_t size;
		lv_text_get_size(&size, text, CAPTION_FONTS[i], 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
		if (size.x <= width) {
			return i;
		}
	}
	return CAPTION_FONT_COUNT - 1;
}

static lv_obj_t *art_caption(lv_obj_t *tile, const char *text, const lv_font_t *font, int width, lv_align_t align,
							 int y, bool shadow) {
	lv_obj_t *label = lv_label_create(tile);
	lv_label_set_text(label, text);
	lv_obj_set_style_text_font(label, font, 0);
	lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
	lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
	lv_obj_set_width(label, width);
	if (shadow) {
		lv_obj_set_style_text_color(label, ART_SHADOW_COLOR, 0);
		lv_obj_set_style_text_opa(label, LV_OPA_70, 0);
		lv_obj_align(label, align, ART_SHADOW_OFFSET, y + ART_SHADOW_OFFSET);
	} else {
		lv_obj_set_style_text_color(label, lv_color_white(), 0);
		lv_obj_align(label, align, 0, y);
	}
	return label;
}

static void add_art_tile(lv_obj_t *grid, const grid_entry_t *entry, int width, int height, art_tile_kind_t kind,
						 const lv_font_t *font) {
	lv_obj_t *tile = lv_btn_create(grid);
	lv_obj_remove_style_all(tile);
	lv_obj_set_size(tile, width, height);
	lv_obj_set_style_opa(tile, LV_OPA_70, LV_STATE_PRESSED);
	lv_obj_set_event_bubble(tile, true);
	lv_obj_set_scrollable(tile, false);

	// Until (or unless) its picture is decoded, the tile shows its classic
	// icon on a card in the tile's shape, so a missing file is not a hole.
	lv_obj_t *picture = lv_image_create(tile);
	lv_obj_set_size(picture, width, height);
	lv_obj_add_style(picture, &theme_style_card, 0);
	lv_obj_set_style_radius(picture, TILE_RADIUS, 0);
	lv_obj_set_style_shadow_width(picture, 0, 0);
	lv_image_set_src(picture, entry->icon);
	lv_image_set_inner_align(picture, LV_IMAGE_ALIGN_CENTER);
	lv_obj_center(picture);

	const char *text = tr(entry->label);
	int text_w = caption_width(width, kind);
	lv_align_t align = LV_ALIGN_BOTTOM_MID;
	int y = -height / 14;
	if (kind == ART_TILE_HERO) {
		y = -height / 16;
	} else if (kind == ART_TILE_BANNER) {
		align = LV_ALIGN_CENTER;
		y = 0;
	}
	art_caption(tile, text, font, text_w, align, y, true);
	art_caption(tile, text, font, text_w, align, y, false);

	if (!hook_tile(tile, entry)) {
		lv_obj_set_style_image_opa(picture, LV_OPA_40, 0);
	}
}

static void lay_out(grid_rec_t *rec) {
	lv_obj_t *grid = rec->grid;
	gui_config_t *cfg = rec->cfg;
	if (!grid || !cfg) {
		return;
	}
	lv_obj_clean(grid);
	art_free(rec);
	rec->art_pending = false;
	// A page scrolled down in one style must not open half-way in the other.
	lv_obj_scroll_to_y(grid, 0, LV_ANIM_OFF);

	int top = rec->clear_corner_buttons ? settingsrow_content_top(cfg) : cfg->top_bar_height;
	int usable_w = cfg->screen_width - (2 * cfg->padding);
	int usable_h = (cfg->screen_height - top) - (2 * cfg->padding) - rec->bottom_inset;
	int columns = rec->columns, rows = rec->rows;

	int tile_w = (usable_w - (columns - 1) * GRID_GAP) / columns;
	int tile_h = (usable_h - (rows - 1) * GRID_GAP) / rows;

	if (!gridpage_artwork()) {
		for (int i = 0; i < rec->count; i++) {
			add_tile(grid, &rec->entries[i], tile_w, tile_h);
		}
		if (rec->scrolls) {
			scrolling_on(grid);
		} else {
			lv_obj_set_scrollable(grid, false);
		}
		return;
	}

	// The pictures may run past the screen where the classic grid did not:
	// the main menu's first tile takes the room of two.
	scrolling_on(grid);

	int half_w = (usable_w - GRID_GAP) / 2;
	int hero_h = usable_h * HERO_SHARE / 100;
	int under_hero_h = (usable_h - hero_h - 2 * GRID_GAP) / 2;
	int banner_h = (usable_h - 2 * GRID_GAP) / 3;

	// Each tile's size and kind first, then the captions: all the tiles of one
	// kind on a page share the size of the longest caption among them.
	enum { MAX_TILES = 32 };
	int sizes_w[MAX_TILES], sizes_h[MAX_TILES];
	art_tile_kind_t kinds[MAX_TILES];
	int count = rec->count < MAX_TILES ? rec->count : MAX_TILES;
	for (int i = 0; i < count; i++) {
		int w = half_w, h = tile_h;
		art_tile_kind_t kind = ART_TILE_SQUARE;
		// Two to a row; a tile left alone on the last row takes all of it.
		int pair_index = i;
		switch (rec->layout) {
		case GRID_ART_HERO:
			if (i == 0) {
				w = usable_w;
				h = hero_h;
				kind = ART_TILE_HERO;
				pair_index = -1;
			} else {
				h = under_hero_h;
				pair_index = i - 1;
			}
			break;
		case GRID_ART_BANNERS:
			w = usable_w;
			h = banner_h;
			kind = ART_TILE_BANNER;
			pair_index = -1;
			break;
		default:
			break;
		}
		if (pair_index >= 0 && pair_index % 2 == 0 && i == count - 1) {
			w = usable_w;
			kind = ART_TILE_WIDE;
		}
		sizes_w[i] = w;
		sizes_h[i] = h;
		kinds[i] = kind;
	}
	// A wide tile is a square one stretched: it captions like the squares.
	int font_for[ART_TILE_BANNER + 1] = {0, 0, 0, 0};
	for (int i = 0; i < count; i++) {
		art_tile_kind_t k = kinds[i] == ART_TILE_WIDE ? ART_TILE_SQUARE : kinds[i];
		int w = kinds[i] == ART_TILE_WIDE ? half_w : sizes_w[i];
		int f = caption_font(tr(rec->entries[i].label), caption_width(w, k), k);
		if (f > font_for[k]) {
			font_for[k] = f;
		}
	}
	font_for[ART_TILE_WIDE] = font_for[ART_TILE_SQUARE];
	for (int i = 0; i < count; i++) {
		add_art_tile(grid, &rec->entries[i], sizes_w[i], sizes_h[i], kinds[i], CAPTION_FONTS[font_for[kinds[i]]]);
	}

	// The pictures wait for the page to be shown, unless it already is.
	rec->art_pending = count > 0;
	lv_obj_t *screen = lv_obj_get_screen(grid);
	if (!rec->load_hooked && screen) {
		lv_obj_add_event_cb(screen, screen_load_start_cb, LV_EVENT_SCREEN_LOAD_START, NULL);
		rec->load_hooked = true;
	}
	if (screen && screen == lv_screen_active()) {
		art_load_all(rec);
	}
}

// The background is in the pictures: a new theme lays the grids out again.
// Pages whose pictures were in are decoded again straight away, so a swipe
// back never uncovers a page without them; the rest wait to be shown.
static void art_theme_refresh(void) {
	if (!gridpage_artwork()) {
		return;
	}
	for (int i = 0; i < grid_count; i++) {
		bool had_art = grids[i].art != NULL;
		lay_out(&grids[i]);
		if (had_art) {
			art_load_all(&grids[i]);
		}
	}
}

void gridpage_set_artwork(bool on) {
	if (gridpage_artwork() == on) {
		return;
	}
	artwork_style = on ? 1 : 0;
	config_set_int("ui", "tile_style", on ? 1 : 0);
	config_save();
	for (int i = 0; i < grid_count; i++) {
		lay_out(&grids[i]);
	}
}

void gridpage_set_art_layout(lv_obj_t *grid, grid_art_layout_t layout) {
	grid_rec_t *rec = rec_find(grid, true);
	if (!rec || rec->layout == layout) {
		return;
	}
	rec->layout = layout;
	if (gridpage_artwork() && rec->cfg) {
		lay_out(rec);
	}
}

void gridpage_set_bottom_inset(lv_obj_t *grid, int px) {
	grid_rec_t *rec = rec_find(grid, true);
	if (!rec || !rec->cfg || px < 0 || rec->bottom_inset == px) {
		return;
	}
	rec->bottom_inset = px;
	int top = rec->clear_corner_buttons ? settingsrow_content_top(rec->cfg) : rec->cfg->top_bar_height;
	lv_obj_set_size(grid, lv_pct(100), rec->cfg->screen_height - top - px);
	lay_out(rec);
}

void gridpage_set_tile(lv_obj_t *grid, int index, const lv_image_dsc_t *icon, const char *label) {
	grid_rec_t *rec = rec_find(grid, false);
	if (!grid || !rec || index < 0 || index >= rec->count) {
		return;
	}
	if (icon) {
		rec->entries[index].icon = icon;
	}
	if (label) {
		rec->entries[index].label = label;
	}
	if (gridpage_artwork()) {
		// The caption sizes itself to the text, and the picture is named after
		// it: the whole page, again.
		bool had_art = rec->art != NULL;
		lay_out(rec);
		if (had_art) {
			art_load_all(rec);
		}
		return;
	}
	lv_obj_t *tile = lv_obj_get_child(grid, index);
	if (!tile) {
		return;
	}
	if (icon) {
		lv_image_set_src(lv_obj_get_child(tile, TILE_ICON_CHILD), icon);
	}
	if (label) {
		lv_label_set_text(lv_obj_get_child(tile, TILE_LABEL_CHILD), tr(label));
	}
}

void gridpage_set_entries(lv_obj_t *grid, gui_config_t *cfg, const grid_entry_t *entries, int count, int columns,
						  int rows, bool clear_corner_buttons) {
	if (!grid) {
		return;
	}
	static bool theme_hooked;
	if (!theme_hooked) {
		theme_register_refresh(art_theme_refresh);
		theme_hooked = true;
	}

	grid_rec_t *rec = rec_find(grid, true);
	if (!rec) {
		// More grids than the table holds: laid out once, classic, and not
		// followed through style changes.
		lv_obj_clean(grid);
		int top = clear_corner_buttons ? settingsrow_content_top(cfg) : cfg->top_bar_height;
		int usable_w = cfg->screen_width - (2 * cfg->padding);
		int usable_h = (cfg->screen_height - top) - (2 * cfg->padding);
		int tile_w = (usable_w - (columns - 1) * GRID_GAP) / columns;
		int tile_h = (usable_h - (rows - 1) * GRID_GAP) / rows;
		for (int i = 0; i < count; i++) {
			add_tile(grid, &entries[i], tile_w, tile_h);
		}
		return;
	}

	art_free(rec);
	free(rec->entries);
	rec->entries = NULL;
	if (count > 0) {
		rec->entries = malloc((size_t)count * sizeof(grid_entry_t));
		if (!rec->entries) {
			count = 0;
		} else {
			memcpy(rec->entries, entries, (size_t)count * sizeof(grid_entry_t));
		}
	}
	rec->cfg = cfg;
	rec->count = count;
	rec->columns = columns;
	rec->rows = rows;
	rec->clear_corner_buttons = clear_corner_buttons;
	lay_out(rec);
}

lv_obj_t *gridpage_build(lv_obj_t *screen, gui_config_t *cfg, const grid_entry_t *entries, int count, int columns,
						 int rows, bool clear_corner_buttons) {
	lv_obj_add_style(screen, &theme_style_screen, 0);

	int top = clear_corner_buttons ? settingsrow_content_top(cfg) : cfg->top_bar_height;

	lv_obj_t *grid = lv_obj_create(screen);
	lv_obj_set_size(grid, lv_pct(100), cfg->screen_height - top);
	lv_obj_align(grid, LV_ALIGN_TOP_LEFT, 0, top);
	lv_obj_set_style_bg_opa(grid, 0, 0);
	lv_obj_set_style_border_width(grid, 0, 0);
	lv_obj_set_style_radius(grid, 0, 0);
	lv_obj_set_style_pad_all(grid, cfg->padding, 0);
	lv_obj_set_style_pad_gap(grid, GRID_GAP, 0);
	lv_obj_set_scrollable(grid, false);

	lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
	// START on the main axis, not CENTER: the tile size is computed for a full
	// `columns` x `rows` grid, so a page with fewer entries reads as that grid
	// with empty places. Centring would drift an odd tile into the middle of
	// its row, giving that page a shape no other one has.
	lv_obj_set_flex_align(grid, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);

	gridpage_set_entries(grid, cfg, entries, count, columns, rows, clear_corner_buttons);

	// The player can be pulled in from any tiled page.
	player_sheet_attach_drag(grid, true);
	// Presses die here (the tiles bubble only one level up), so the grid must
	// carry the swipe-back drag itself, like the lists do.
	switcher_attach_back_gesture(grid);

	// Handed back for the same reason: a caller that wants a gesture of its own
	// on the page has to put it on this object, because nothing below it
	// bubbles any further.
	return grid;
}

void gridpage_set_scrolling(lv_obj_t *grid) {
	if (!grid) {
		return;
	}
	grid_rec_t *rec = rec_find(grid, true);
	if (rec) {
		rec->scrolls = true;
	}
	scrolling_on(grid);
}

static void scrolling_on(lv_obj_t *grid) {
	lv_obj_set_scrollable(grid, true);
	lv_obj_set_scroll_dir(grid, LV_DIR_VER);
	lv_obj_set_scrollbar_mode(grid, LV_SCROLLBAR_MODE_ACTIVE);
	// No give past either end, so the page does not bounce under a pull from
	// the bottom edge, which belongs to the album carousel
	// (coverflow_attach_edge).
	lv_obj_set_scroll_elastic(grid, false);
}

// How long the scrollbar stays up when a page that scrolls is shown: long
// enough to be seen, short enough not to sit over the tiles.
#define SCROLL_HINT_MS 1500

static lv_timer_t *scroll_hint_timer;
static lv_obj_t *scroll_hint_grid;

static void scroll_hint_end_cb(lv_timer_t *timer) {
	(void)timer;
	scroll_hint_timer = NULL; // a repeat count of one deletes the timer after this call
	if (scroll_hint_grid) {
		lv_obj_set_scrollbar_mode(scroll_hint_grid, LV_SCROLLBAR_MODE_ACTIVE);
		scroll_hint_grid = NULL;
	}
}

void gridpage_hint_scroll(lv_obj_t *grid) {
	if (!grid || !lv_obj_is_scrollable(grid)) {
		return;
	}
	// The page's real size: on its first showing nothing has laid it out yet.
	lv_obj_update_layout(grid);
	if (lv_obj_get_scroll_top(grid) + lv_obj_get_scroll_bottom(grid) <= 0) {
		return; // everything fits, nothing to hint at
	}
	if (scroll_hint_timer) {
		lv_timer_delete(scroll_hint_timer);
		scroll_hint_timer = NULL;
		if (scroll_hint_grid && scroll_hint_grid != grid) {
			lv_obj_set_scrollbar_mode(scroll_hint_grid, LV_SCROLLBAR_MODE_ACTIVE);
		}
	}
	scroll_hint_grid = grid;
	lv_obj_set_scrollbar_mode(grid, LV_SCROLLBAR_MODE_ON);
	scroll_hint_timer = lv_timer_create(scroll_hint_end_cb, SCROLL_HINT_MS, NULL);
	lv_timer_set_repeat_count(scroll_hint_timer, 1);
}

// What the empty panel was built with, so it can go back to saying "scan"
// after it has said "no card", and the check that waits for the card.
typedef struct {
	const lv_image_dsc_t *icon;
	const char *text;
	lv_timer_t *card_timer;
	void (*card_back)(void);
} empty_panel_t;

// How often a panel saying "no card" looks for the card again.
#define CARD_CHECK_MS 1000

lv_obj_t *gridpage_empty_panel(lv_obj_t *screen, gui_config_t *cfg, const lv_image_dsc_t *icon, const char *text,
							   lv_event_cb_t scan_cb) {
	int top = settingsrow_content_top(cfg);

	lv_obj_t *panel = lv_obj_create(screen);
	lv_obj_remove_style_all(panel);
	lv_obj_set_size(panel, lv_pct(100), cfg->screen_height - top);
	lv_obj_align(panel, LV_ALIGN_TOP_LEFT, 0, top);
	lv_obj_set_style_pad_hor(panel, cfg->padding * 2, 0);
	lv_obj_set_style_pad_bottom(panel, cfg->padding * 2, 0);
	lv_obj_set_style_pad_row(panel, 22, 0);
	lv_obj_set_scrollable(panel, false);
	lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);
	lv_obj_set_flex_align(panel, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
	lv_obj_set_hidden(panel, true);

	lv_obj_t *picture = lv_image_create(panel);
	lv_image_set_src(picture, icon);
	lv_obj_add_style(picture, &theme_style_icon, 0);
	lv_obj_set_style_image_recolor_opa(picture, LV_OPA_COVER, 0);

	lv_obj_t *label = lv_label_create(panel);
	lv_label_set_text(label, tr(text));
	lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
	lv_obj_set_width(label, lv_pct(100));
	lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
	lv_obj_add_style(label, &theme_style_text_dim, 0);
	lv_obj_set_style_text_font(label, &font_ui_24, 0);

	lv_obj_t *button = lv_btn_create(panel);
	lv_obj_set_size(button, 240, 68);
	lv_obj_add_style(button, &theme_style_card_pressed, LV_STATE_PRESSED);
	lv_obj_set_style_bg_color(button, theme()->accent, 0);
	lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
	lv_obj_set_style_radius(button, LV_RADIUS_CIRCLE, 0);
	lv_obj_set_style_shadow_width(button, 0, 0);
	lv_obj_add_event_cb(button, scan_cb, LV_EVENT_CLICKED, NULL);

	lv_obj_t *button_label = lv_label_create(button);
	lv_label_set_text(button_label, tr("scan"));
	lv_obj_set_style_text_font(button_label, &font_ui_24, 0);
	lv_obj_set_style_text_color(button_label, lv_color_white(), 0);
	lv_obj_center(button_label);

	empty_panel_t *state = calloc(1, sizeof(*state));
	if (state) {
		state->icon = icon;
		state->text = text;
	}
	lv_obj_set_user_data(panel, state);

	return panel;
}

// The panel's picture, line and button, in the order gridpage_empty_panel()
// creates them.
static void empty_panel_say(lv_obj_t *panel, const lv_image_dsc_t *icon, const char *text, bool button) {
	lv_image_set_src(lv_obj_get_child(panel, 0), icon);
	lv_label_set_text(lv_obj_get_child(panel, 1), tr(text));
	lv_obj_set_hidden(lv_obj_get_child(panel, 2), !button);
}

static void stop_card_check(empty_panel_t *state) {
	if (state && state->card_timer) {
		lv_timer_pause(state->card_timer);
	}
}

static void card_check_cb(lv_timer_t *timer) {
	lv_obj_t *panel = lv_timer_get_user_data(timer);
	empty_panel_t *state = lv_obj_get_user_data(panel);
	// Only while the panel is up on the page on show; a page left behind looks
	// again when it is opened.
	if (!state || lv_obj_is_hidden(panel) || lv_obj_get_screen(panel) != lv_screen_active()) {
		lv_timer_pause(timer);
		return;
	}
	if (gui_card_available()) {
		lv_timer_pause(timer);
		if (state->card_back) {
			state->card_back();
		}
	}
}

void gridpage_show_no_card(lv_obj_t *grid, lv_obj_t *panel, void (*card_back)(void)) {
	if (grid) {
		lv_obj_set_hidden(grid, true);
	}
	if (!panel) {
		return;
	}
	empty_panel_say(panel, &icon_sd_card, usb_storage_active() ? "usb_storage_shared" : "sd_card_missing", false);
	lv_obj_set_hidden(panel, false);

	empty_panel_t *state = lv_obj_get_user_data(panel);
	if (!state) {
		return;
	}
	state->card_back = card_back;
	if (!state->card_timer) {
		state->card_timer = lv_timer_create(card_check_cb, CARD_CHECK_MS, panel);
	}
	lv_timer_resume(state->card_timer);
}

void gridpage_show_empty(lv_obj_t *grid, lv_obj_t *panel, bool empty) {
	if (grid) {
		if (empty) {
			lv_obj_set_hidden(grid, true);
		} else {
			lv_obj_set_hidden(grid, false);
		}
	}
	if (panel) {
		empty_panel_t *state = lv_obj_get_user_data(panel);
		stop_card_check(state);
		if (state) {
			empty_panel_say(panel, state->icon, state->text, true);
		}
		if (empty) {
			// The accent may have changed since the panel was built.
			lv_obj_set_style_bg_color(lv_obj_get_child(panel, 2), theme()->accent, 0);
			lv_obj_set_hidden(panel, false);
		} else {
			lv_obj_set_hidden(panel, true);
		}
	}
}
