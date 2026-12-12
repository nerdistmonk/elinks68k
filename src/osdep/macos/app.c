/* The 68k Mac OS application: Toolbox start-up, the ELinks window, menus
 * and event handling. select() (vfd.c) calls mac_app_events() while it
 * waits, so events are handled whenever ELinks is idle. */

#include <string.h>

#include <AppleEvents.h>
#include <Devices.h>
#include <Dialogs.h>
#include <Events.h>
#include <Fonts.h>
#include <Gestalt.h>
#include <Memory.h>
#include <Menus.h>
#include <Quickdraw.h>
#include <TextEdit.h>
#include <ToolUtils.h>
#include <Windows.h>

#include "osdep/macos/macintern.h"

#define MBAR_ID		128
#define APPLE_MENU	128
#define FILE_MENU	129
#define EDIT_MENU	130
#define ABOUT_ALERT	128

enum { APPLE_ABOUT = 1 };
enum { FILE_QUIT = 1 };

/* Terminal size of the window; fixed until the console window (M4). */
#define TERM_COLS	80
#define TERM_ROWS	25
#define TERM_FONT_SIZE	9
#define TERM_MARGIN	4

static WindowPtr window;
static int quit_requested;
static int cell_width = 6, cell_height = 11;

static void
request_quit(void)
{
	if (!quit_requested) {
		quit_requested = 1;
		mac_request_quit();
	}
}

/* Required Apple events */

static pascal OSErr
handle_open_app(const AppleEvent *event, AppleEvent *reply, long refcon)
{
	return noErr;
}

static pascal OSErr
handle_documents(const AppleEvent *event, AppleEvent *reply, long refcon)
{
	return errAEEventNotHandled;
}

static pascal OSErr
handle_quit(const AppleEvent *event, AppleEvent *reply, long refcon)
{
	request_quit();
	return noErr;
}

static void
install_apple_events(void)
{
	long response;

	if (Gestalt(gestaltAppleEventsAttr, &response) != noErr
	    || !(response & (1L << gestaltAppleEventsPresent)))
		return;

	AEInstallEventHandler(kCoreEventClass, kAEOpenApplication,
			      NewAEEventHandlerUPP(handle_open_app), 0, false);
	AEInstallEventHandler(kCoreEventClass, kAEOpenDocuments,
			      NewAEEventHandlerUPP(handle_documents), 0, false);
	AEInstallEventHandler(kCoreEventClass, kAEPrintDocuments,
			      NewAEEventHandlerUPP(handle_documents), 0, false);
	AEInstallEventHandler(kCoreEventClass, kAEQuitApplication,
			      NewAEEventHandlerUPP(handle_quit), 0, false);
}

/* Menus */

static void
do_menu(long choice)
{
	short menu = choice >> 16;
	short item = choice & 0xFFFF;

	switch (menu) {
	case APPLE_MENU:
		if (item == APPLE_ABOUT) {
			Alert(ABOUT_ALERT, NULL);
		} else {
			Str255 name;

			GetMenuItemText(GetMenuHandle(APPLE_MENU), item, name);
			OpenDeskAcc(name);
		}
		break;
	case FILE_MENU:
		if (item == FILE_QUIT) request_quit();
		break;
	case EDIT_MENU:
		/* Only desk accessories use the Edit menu so far. */
		SystemEdit(item - 1);
		break;
	}
	HiliteMenu(0);
}

static void
update_menus(void)
{
	MenuHandle edit = GetMenuHandle(EDIT_MENU);
	WindowPtr front = FrontWindow();

	/* The Edit menu is for desk accessories. */
	if (front && ((WindowPeek) front)->windowKind < 0)
		EnableItem(edit, 0);
	else
		DisableItem(edit, 0);
	DrawMenuBar();
}

/* Events */

static void
do_mouse_down(EventRecord *event)
{
	WindowPtr win;
	short part = FindWindow(event->where, &win);

	switch (part) {
	case inMenuBar:
		update_menus();
		do_menu(MenuSelect(event->where));
		break;
	case inSysWindow:
		SystemClick(event, win);
		break;
	case inDrag:
		DragWindow(win, event->where, &qd.screenBits.bounds);
		break;
	case inGoAway:
		if (win == window && TrackGoAway(win, event->where))
			request_quit();
		break;
	case inContent:
		if (win != FrontWindow()) SelectWindow(win);
		break;
	}
}

static void
do_key_down(EventRecord *event)
{
	char c = event->message & charCodeMask;

	if (event->modifiers & cmdKey) {
		if (event->what == keyDown) {
			update_menus();
			do_menu(MenuKey(c));
		}
		return;
	}
	mac_console_input(&c, 1);
}

static void
do_update(WindowPtr win)
{
	GrafPtr saved;

	GetPort(&saved);
	SetPort(win);
	BeginUpdate(win);
	EraseRect(&win->portRect);
	EndUpdate(win);
	SetPort(saved);
}

static void
handle_event(EventRecord *event)
{
	switch (event->what) {
	case mouseDown:
		do_mouse_down(event);
		break;
	case keyDown:
	case autoKey:
		do_key_down(event);
		break;
	case updateEvt:
		do_update((WindowPtr) event->message);
		break;
	case kHighLevelEvent:
		AEProcessAppleEvent(event);
		break;
	}
}

int
mac_app_events(long ticks)
{
	EventRecord event;

	if (WaitNextEvent(everyEvent, &event, ticks, NULL))
		handle_event(&event);
	return quit_requested;
}

/* Start-up and shut-down */

void
mac_app_init(void)
{
	FontInfo info;
	Rect bounds;
	int i;

	MaxApplZone();
	for (i = 0; i < 8; i++) MoreMasters();

	InitGraf(&qd.thePort);
	InitFonts();
	InitWindows();
	InitMenus();
	TEInit();
	InitDialogs(NULL);
	InitCursor();
	FlushEvents(everyEvent, 0);

	SetMenuBar(GetNewMBar(MBAR_ID));
	AppendResMenu(GetMenuHandle(APPLE_MENU), 'DRVR');
	update_menus();

	install_apple_events();

	/* Created hidden, then sized for the terminal in Monaco 9. The font
	 * is set and measured in the window's own port: changing the Window
	 * Manager port's font would change the menu bar's for every
	 * application. */
	SetRect(&bounds, 0, 0, TERM_COLS * cell_width + 2 * TERM_MARGIN,
		TERM_ROWS * cell_height + 2 * TERM_MARGIN);
	OffsetRect(&bounds, 10, GetMBarHeight() + 30);

	window = NewCWindow(NULL, &bounds, (ConstStr255Param) "\pELinks", false,
			    noGrowDocProc, (WindowPtr) -1, true, 0);
	if (!window) return;

	SetPort(window);
	TextFont(kFontIDMonaco);
	TextSize(TERM_FONT_SIZE);
	GetFontInfo(&info);
	cell_width = CharWidth('M');
	cell_height = info.ascent + info.descent + info.leading;
	SizeWindow(window, TERM_COLS * cell_width + 2 * TERM_MARGIN,
		   TERM_ROWS * cell_height + 2 * TERM_MARGIN, false);
	ShowWindow(window);
}

void
mac_app_done(void)
{
	if (window) {
		DisposeWindow(window);
		window = NULL;
	}
}

void
mac_app_terminal_size(int *cols, int *rows, int *cw, int *ch)
{
	*cols = TERM_COLS;
	*rows = TERM_ROWS;
	*cw = cell_width;
	*ch = cell_height;
}

long
mac_app_free_mem(void)
{
	return FreeMem();
}
