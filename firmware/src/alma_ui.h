// Alma's on-screen care row: need bars, Feed and Sleep buttons (bottom of the face screen).
// Gestures on Alma herself (see alma_ui_tap): 1 tap = pet, 2 taps = feed,
// 3 taps = sleep/wake. The buttons are the same actions, for when they work.
// alma_ui_show_line() is the ritual line: one short sentence (goodnight /
// good morning) shown above the care row for a few seconds, then hidden.
// The fidget spinner opens on a long press on Alma's face (see
// alma_ui_canvas_event): hold >= 900 ms without moving, and the game
// opens; it never fires on a tap, so the 1/2/3-tap gestures are safe.
#pragma once
#include "lvgl.h"
void alma_ui_build(lv_obj_t *face);
void alma_ui_tap(void);   // called from the face canvas click handler (see the patch)
void alma_ui_canvas_event(lv_event_t *e);   // long-press entry for the spinner (see the patch)
void alma_ui_show_line(const char *text, int seconds);   // ritual line, "" or NULL hides it
void alma_ui_hide_line(void);
