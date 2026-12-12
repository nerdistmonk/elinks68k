/* The 68k Mac OS application: Toolbox start-up, menus and event handling.
 * The window itself is console.c's. select() (vfd.c) calls
 * mac_app_events() while it waits, so events are handled whenever ELinks
 * is idle. */

#include <string.h>

#include <AppleEvents.h>
#include <Devices.h>
#include <Dialogs.h>
#include <Events.h>
#include <Fonts.h>
#include <Gestalt.h>
#include <Memory.h>
#include <Menus.h>
#include <OSUtils.h>
#include <Quickdraw.h>
#include <TextEdit.h>
#include <ToolUtils.h>
#include <Windows.h>

#include "osdep/macos/console.h"
#include "osdep/macos/macintern.h"

#define MBAR_ID		128
#define APPLE_MENU	128
#define FILE_MENU	129
#define EDIT_MENU	130
#define ABOUT_ALERT	128

enum { APPLE_ABOUT = 1 };
enum { FILE_QUIT = 1 };
enum { EDIT_UNDO = 1, EDIT_CUT = 3, EDIT_COPY, EDIT_PASTE, EDIT_CLEAR };

static WindowPtr window;
static int quit_requested;
static int wake_requested;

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
		if (SystemEdit(item - 1)) break;	/* a desk accessory's */
		if (FrontWindow() != window) break;
		if (item == EDIT_COPY) console_copy();
		else if (item == EDIT_PASTE) console_paste();
		break;
	}
	HiliteMenu(0);
}

static void
update_menus(void)
{
	static const short items[] = {
		EDIT_UNDO, EDIT_CUT, EDIT_COPY, EDIT_PASTE, EDIT_CLEAR
	};
	MenuHandle edit = GetMenuHandle(EDIT_MENU);
	WindowPtr front = FrontWindow();
	int da = front && ((WindowPeek) front)->windowKind < 0;
	int ours = front && front == window;
	unsigned i;

	/* Desk accessories get the whole Edit menu, the ELinks window
	 * Copy and Paste. */
	for (i = 0; i < sizeof(items) / sizeof(items[0]); i++) {
		if (da || (ours && (items[i] == EDIT_COPY || items[i] == EDIT_PASTE)))
			EnableItem(edit, items[i]);
		else
			DisableItem(edit, items[i]);
	}
	if (da || ours)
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
	case inGrow:
		if (win == window) console_grow(event->where);
		break;
	case inZoomIn:
	case inZoomOut:
		if (win == window) console_zoom(event->where, part);
		break;
	case inContent:
		if (win != FrontWindow())
			SelectWindow(win);
		else if (win == window)
			console_click(event);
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
	if (window && FrontWindow() == window) console_key(event);
}

static void
do_update(WindowPtr win)
{
	GrafPtr saved;

	if (win == window) {
		console_update();
		return;
	}
	GetPort(&saved);
	SetPort(win);
	BeginUpdate(win);
	EndUpdate(win);
	SetPort(saved);
}

static void
handle_event(EventRecord *event)
{
	/* The event's time, position and data, and when it is handled. */
	mac_entropy_add(event, sizeof(*event));
	mac_entropy_sample();

	switch (event->what) {
	case mouseDown:
		do_mouse_down(event);
		break;
	case mouseUp:
		console_mouse_up(event);
		break;
	case keyDown:
	case autoKey:
		do_key_down(event);
		break;
	case updateEvt:
		do_update((WindowPtr) event->message);
		break;
	case activateEvt:
		if ((WindowPtr) event->message == window)
			console_activate(event->modifiers & activeFlag);
		break;
	case osEvt:
		if (((event->message >> 24) & 0xFF) == suspendResumeMessage
		    && FrontWindow() == window)
			console_activate(event->message & resumeFlag);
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

	/* While the button is held, poll the mouse for drags. */
	if (console_tracking() && ticks > 2) ticks = 2;
	if (WaitNextEvent(everyEvent, &event, ticks, NULL))
		handle_event(&event);
	console_track();

	if (wake_requested) {
		wake_requested = 0;
		return 1;
	}
	return quit_requested;
}

void
mac_app_wake(void)
{
	wake_requested = 1;
}

/* Start-up and shut-down */

void
mac_app_init(void)
{
	int i;

	{
		/* Start-up state for the random generator's seed. */
		unsigned long now;
		long mem = FreeMem();
		void *stack = &now;

		GetDateTime(&now);
		mac_entropy_add(&now, sizeof(now));
		mac_entropy_add(&mem, sizeof(mem));
		mac_entropy_add(&stack, sizeof(stack));
		mac_entropy_sample();
	}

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

	install_apple_events();

	window = console_create();
	update_menus();
}

void
mac_app_done(void)
{
	console_dispose();
	window = NULL;
}

void
mac_app_terminal_size(int *cols, int *rows, int *cw, int *ch)
{
	console_size(cols, rows, cw, ch);
}

long
mac_app_free_mem(void)
{
	return FreeMem();
}
