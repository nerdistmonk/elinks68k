#ifndef EL__OSDEP_MACOS_CONSOLE_H
#define EL__OSDEP_MACOS_CONSOLE_H

/* The ELinks window (console.c), for app.c. Uses Mac OS types. */

#include <Events.h>
#include <Windows.h>

/* Creates and shows the window. Returns NULL if it could not be made. */
WindowPtr console_create(void);
void console_dispose(void);

void console_update(void);
void console_activate(int active);

/* Mouse down in the content, mouse up, and the drag poll while the button
 * is held (console_tracking() says whether it is). */
void console_click(const EventRecord *event);
void console_mouse_up(const EventRecord *event);
int console_tracking(void);
void console_track(void);

/* A key that is not a menu command. */
void console_key(const EventRecord *event);

void console_grow(Point where);
void console_zoom(Point where, short part);

/* Edit > Copy and Edit > Paste. */
void console_copy(void);
void console_paste(void);

void console_size(int *cols, int *rows, int *cell_w, int *cell_h);

#endif
