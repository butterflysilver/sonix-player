#ifndef READALONG_H
#define READALONG_H

#include "src/gui/shell/gui.h"

#include "lvgl/lvgl.h"

// Read-along books: a picture book whose pages turn themselves while the
// story plays, the way the "book and tape" sets did, for a child who does
// not read yet.
//
// A book is a folder in `ReadAlong` at the root of the card:
//
//   ReadAlong/101 Dalmatians/
//     cover.jpg        shown on the shelf, and while the story's introduction
//                      plays (optional: the first page stands in)
//     story.mp3        the narration; any audio format the player decodes
//     pages/01.jpg ... the pages, baseline JPEG, at most the screen's width
//     pages.txt        one line per page: the page number and the second of
//                      the story it begins at ("1 12.5"); a page with no line
//                      is turned by hand only
//
// The shelf lists the folders; the reader shows a page, plays the story and
// turns the page at its second. Three big buttons under the square page, for
// small hands: back a page, play/pause, on a page (the story jumps with a
// turn), and a wide Back row under them. A tap on the picture itself pauses
// and resumes. Leaving the page stops the story.

extern lv_obj_t *readalong_shelf_screen;
extern lv_obj_t *readalong_screen;

void readalong_init(gui_config_t *cfg);

// Opens the shelf: the main menu's tile.
void readalong_open(void);

#endif /* READALONG_H */
