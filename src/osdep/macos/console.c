/* The ELinks window: a grid of character cells in Monaco 9. ELinks writes
 * VT100/ECMA-48 control sequences to the console descriptor (vfd.c), which
 * this file interprets into the grid and draws with Color QuickDraw. Keys,
 * mouse clicks and pasted text are turned into the input sequences that
 * ELinks already decodes from terminals (terminal/kbd.c). */

#include <stdlib.h>
#include <string.h>

#include <Events.h>
#include <Fonts.h>
#include <MacMemory.h>
#include <Quickdraw.h>
#include <Scrap.h>
#include <ToolUtils.h>
#include <Windows.h>

#include "osdep/macos/console.h"
#include "osdep/macos/macintern.h"

#define FONT_SIZE	9
#define MARGIN		4	/* left, top and bottom of the grid */
#define GROW_SIZE	15	/* right of the grid: the grow box's column */
#define START_COLS	80
#define START_ROWS	25
#define MIN_COLS	20
#define MIN_ROWS	5

/* Cell attributes */
enum {
	A_BOLD = 1,
	A_ITALIC = 2,
	A_UNDERLINE = 4,
	A_STRIKE = 8,
	A_REVERSE = 16,
	A_GRAPHICS = 32,	/* a VT100 line-drawing character */
};

/* Cell colours: 0-255 index the 256-colour palette, COLOR_16 + n the
 * 16-colour one (SGR 30-37 and 40-47), COLOR_DEFAULT is the default. */
#define COLOR_16	0x100
#define COLOR_DEFAULT	0xFFFF

struct cell {
	unsigned char ch;
	unsigned char attr;
	unsigned short fg, bg;
};

static unsigned long palette16[16];
static unsigned long palette256[256];

static WindowPtr window;
static int cell_w = 6, cell_h = 11, ascent = 9;

static struct cell *grid;
static unsigned char *dirty;	/* one flag per row */
static int cols, rows;

/* The cursor, the current rendition, and what the screen shows. */
static int cur_x, cur_y;
static int saved_x, saved_y;
static struct cell pen = { ' ', 0, COLOR_DEFAULT, COLOR_DEFAULT };
static int g0_graphics, g1_graphics, shifted_out;
static int shown_cursor_x = -1, shown_cursor_y = -1;

/* The control sequence parser. */
enum parse_state { S_TEXT, S_ESC, S_CHARSET, S_CSI, S_OSC, S_OSC_ESC };
#define MAX_PARAMS 16
static enum parse_state state;
static unsigned char charset_slot;
static int params[MAX_PARAMS];
static int nparams;
static int csi_private;

static int mouse_reporting;
static int tracking, track_button, track_x, track_y;

/* Palette and grid */

void
mac_console_set_color(int table, int index, unsigned long rgb)
{
	if (table == 16 && index >= 0 && index < 16)
		palette16[index] = rgb;
	else if (table == 256 && index >= 0 && index < 256)
		palette256[index] = rgb;
}

static void
clear_cells(struct cell *c, int n)
{
	while (n-- > 0) {
		c->ch = ' ';
		c->attr = 0;
		c->fg = pen.fg;
		c->bg = pen.bg;
		c++;
	}
}

static int
set_grid_size(int new_cols, int new_rows)
{
	struct cell *new_grid;
	unsigned char *new_dirty;
	int y, keep;

	new_grid = malloc(sizeof(*new_grid) * new_cols * new_rows);
	new_dirty = malloc(new_rows);
	if (!new_grid || !new_dirty) {
		free(new_grid);
		free(new_dirty);
		return -1;
	}

	keep = cols < new_cols ? cols : new_cols;
	for (y = 0; y < new_rows; y++) {
		struct cell *row = new_grid + y * new_cols;

		if (grid && y < rows) {
			memcpy(row, grid + y * cols, sizeof(*row) * keep);
			clear_cells(row + keep, new_cols - keep);
		} else {
			clear_cells(row, new_cols);
		}
	}
	memset(new_dirty, 1, new_rows);

	free(grid);
	free(dirty);
	grid = new_grid;
	dirty = new_dirty;
	cols = new_cols;
	rows = new_rows;
	if (cur_x > cols) cur_x = cols;
	if (cur_y >= rows) cur_y = rows - 1;
	shown_cursor_x = shown_cursor_y = -1;
	return 0;
}

static int
ensure_grid(void)
{
	return grid || !set_grid_size(START_COLS, START_ROWS) ? 0 : -1;
}

/* Drawing */

static int
mono_screen(void)
{
	GDHandle device = GetMainDevice();

	return device && (**(**device).gdPMap).pixelSize == 1;
}

static unsigned long
color_rgb(unsigned short color, int bold, int fg)
{
	if (color == COLOR_DEFAULT) return palette16[fg ? 7 : 0];
	if (color >= COLOR_16) {
		int n = color - COLOR_16;

		/* In 16-colour mode, ELinks gives bright foregrounds as
		 * bold plus the dark colour. */
		if (fg && bold && n < 8) n += 8;
		return palette16[n & 15];
	}
	return palette256[color & 255];
}

static int
luminance(unsigned long rgb)
{
	return (((rgb >> 16) & 0xFF) * 30 + ((rgb >> 8) & 0xFF) * 59
		+ (rgb & 0xFF) * 11) / 100;
}

static void
set_rgb(RGBColor *c, unsigned long rgb)
{
	c->red = ((rgb >> 16) & 0xFF) * 257;
	c->green = ((rgb >> 8) & 0xFF) * 257;
	c->blue = (rgb & 0xFF) * 257;
}

/* Sets the port's colours for a cell; on a 1-bit screen each colour
 * becomes black or white, keeping the text visible. */
static void
set_cell_colors(const struct cell *c, int reverse, int mono)
{
	unsigned long fg = color_rgb(c->fg, c->attr & A_BOLD, 1);
	unsigned long bg = color_rgb(c->bg, 0, 0);
	RGBColor rgb;

	if (reverse) {
		unsigned long t = fg;

		fg = bg;
		bg = t;
	}
	if (mono) {
		int bg_white = luminance(bg) >= 128;
		int fg_white = luminance(fg) >= 128;

		if (fg_white == bg_white) fg_white = !bg_white;
		fg = fg_white ? 0xFFFFFF : 0;
		bg = bg_white ? 0xFFFFFF : 0;
	}
	set_rgb(&rgb, fg);
	RGBForeColor(&rgb);
	set_rgb(&rgb, bg);
	RGBBackColor(&rgb);
}

/* VT100 line drawing: which half-lines each character has. */
enum { L_LEFT = 1, L_RIGHT = 2, L_UP = 4, L_DOWN = 8 };

static int
graphics_lines(unsigned char ch)
{
	switch (ch) {
	case 'j': return L_UP | L_LEFT;
	case 'k': return L_DOWN | L_LEFT;
	case 'l': return L_DOWN | L_RIGHT;
	case 'm': return L_UP | L_RIGHT;
	case 'n': return L_LEFT | L_RIGHT | L_UP | L_DOWN;
	case 'q': return L_LEFT | L_RIGHT;
	case 't': return L_UP | L_DOWN | L_RIGHT;
	case 'u': return L_UP | L_DOWN | L_LEFT;
	case 'v': return L_LEFT | L_RIGHT | L_UP;
	case 'w': return L_LEFT | L_RIGHT | L_DOWN;
	case 'x': return L_UP | L_DOWN;
	default: return 0;
	}
}

static void
cell_rect(Rect *r, int x, int y, int n)
{
	r->left = MARGIN + x * cell_w;
	r->top = MARGIN + y * cell_h;
	r->right = r->left + n * cell_w;
	r->bottom = r->top + cell_h;
}

static void
draw_graphics(const struct cell *c, const Rect *r)
{
	int lines = graphics_lines(c->ch);
	int cx = r->left + cell_w / 2;
	int cy = r->top + cell_h / 2;

	if (c->ch == 'a') {
		FillRect(r, &qd.gray);
		return;
	}
	if (!lines) {
		MoveTo(r->left, r->top + ascent);
		DrawChar(c->ch);
		return;
	}
	if (lines & L_LEFT) { MoveTo(r->left, cy); LineTo(cx, cy); }
	if (lines & L_RIGHT) { MoveTo(cx, cy); LineTo(r->right - 1, cy); }
	if (lines & L_UP) { MoveTo(cx, r->top); LineTo(cx, cy); }
	if (lines & L_DOWN) { MoveTo(cx, cy); LineTo(cx, r->bottom - 1); }
}

/* Draws @n cells of row @y from column @x that share a rendition. */
static void
draw_run(int x, int y, int n, int cursor, int mono)
{
	const struct cell *c = grid + y * cols + x;
	char text[256];
	Rect r, fill;
	int i;

	cell_rect(&r, x, y, n);
	/* Cells at the edges also colour the margin beside them. */
	fill = r;
	if (x == 0) fill.left = 0;
	if (y == 0) fill.top = 0;
	if (x + n == cols) fill.right = window->portRect.right;
	if (y == rows - 1) fill.bottom = window->portRect.bottom;
	ClipRect(&fill);
	set_cell_colors(c, ((c->attr & A_REVERSE) != 0) ^ cursor, mono);
	EraseRect(&fill);
	ClipRect(&r);

	if (c->attr & A_GRAPHICS) {
		for (i = 0; i < n; i++) {
			Rect cr;

			cell_rect(&cr, x + i, y, 1);
			draw_graphics(c + i, &cr);
		}
	} else {
		if (n > (int) sizeof(text)) n = sizeof(text);
		for (i = 0; i < n; i++) text[i] = c[i].ch;
		TextFace(c->attr & A_ITALIC ? italic : normal);
		MoveTo(r.left, r.top + ascent);
		DrawText(text, 0, n);
		if (c->attr & A_BOLD) {
			/* Overstrike: QuickDraw's bold is wider than a cell. */
			MoveTo(r.left + 1, r.top + ascent);
			DrawText(text, 0, n);
		}
		TextFace(normal);
	}
	if (c->attr & A_UNDERLINE) {
		MoveTo(r.left, r.top + ascent + 1);
		LineTo(r.right - 1, r.top + ascent + 1);
	}
	if (c->attr & A_STRIKE) {
		MoveTo(r.left, r.top + cell_h / 2);
		LineTo(r.right - 1, r.top + cell_h / 2);
	}
}

static int
same_rendition(const struct cell *a, const struct cell *b)
{
	return a->attr == b->attr && a->fg == b->fg && a->bg == b->bg;
}

static void
draw_row(int y, int mono)
{
	const struct cell *row = grid + y * cols;
	int x = 0;

	while (x < cols) {
		int cursor = (y == cur_y && x == cur_x);
		int n = 1;

		if (!cursor) {
			while (x + n < cols && same_rendition(row + x, row + x + n)
			       && !(y == cur_y && x + n == cur_x))
				n++;
		}
		draw_run(x, y, n, cursor, mono);
		x += n;
	}
}

static void
draw_grow_box(void)
{
	Rect r = window->portRect;

	r.left = r.right - GROW_SIZE;
	r.top = r.bottom - GROW_SIZE;
	ForeColor(blackColor);
	BackColor(whiteColor);
	ClipRect(&r);
	DrawGrowIcon(window);
}

/* Draws the dirty rows and moves the cursor. */
static void
draw_dirty(void)
{
	GrafPtr saved;
	int mono, y, corner;

	if (!window || !grid) return;
	if (cur_x != shown_cursor_x || cur_y != shown_cursor_y) {
		if (shown_cursor_y >= 0 && shown_cursor_y < rows)
			dirty[shown_cursor_y] = 1;
		if (cur_y >= 0 && cur_y < rows) dirty[cur_y] = 1;
	}

	GetPort(&saved);
	SetPort(window);
	mono = mono_screen();
	corner = dirty[rows - 1];
	for (y = 0; y < rows; y++) {
		if (dirty[y]) {
			draw_row(y, mono);
			dirty[y] = 0;
		}
	}
	shown_cursor_x = cur_x;
	shown_cursor_y = cur_y;
	/* The bottom row's margin runs under the grow box. */
	if (corner) draw_grow_box();
	ClipRect(&window->portRect);
	SetPort(saved);
}

void
console_update(void)
{
	GrafPtr saved;
	RGBColor bg;

	if (!window) return;
	GetPort(&saved);
	SetPort(window);
	BeginUpdate(window);
	set_rgb(&bg, mono_screen() ? 0 : palette16[0]);
	RGBBackColor(&bg);
	EraseRect(&window->portRect);
	if (grid) memset(dirty, 1, rows);
	draw_dirty();
	SetPort(window);
	draw_grow_box();
	ClipRect(&window->portRect);
	EndUpdate(window);
	SetPort(saved);
}

void
console_activate(int active)
{
	GrafPtr saved;

	if (!window) return;
	GetPort(&saved);
	SetPort(window);
	draw_grow_box();
	ClipRect(&window->portRect);
	SetPort(saved);
}

/* Output: the control sequence interpreter */

static void
scroll_up(void)
{
	memmove(grid, grid + cols, sizeof(*grid) * cols * (rows - 1));
	clear_cells(grid + cols * (rows - 1), cols);
	memset(dirty, 1, rows);
}

static void
line_feed(void)
{
	if (cur_y + 1 < rows)
		cur_y++;
	else
		scroll_up();
}

static void
put_char(unsigned char ch)
{
	struct cell *c;
	int graphics = shifted_out ? g1_graphics : g0_graphics;

	/* The wrap is delayed until the next character, as in VT100s, so
	 * the bottom right cell can be written without scrolling. */
	if (cur_x >= cols) {
		cur_x = 0;
		line_feed();
	}
	c = grid + cur_y * cols + cur_x;
	*c = pen;
	c->ch = ch;
	if (graphics && ch >= 0x5F && ch <= 0x7E) c->attr |= A_GRAPHICS;
	dirty[cur_y] = 1;
	cur_x++;
}

static int
param(int i, int def)
{
	return i < nparams && params[i] > 0 ? params[i] : def;
}

static void
erase(int from_x, int from_y, int to_x, int to_y)
{
	int y;

	for (y = from_y; y <= to_y && y < rows; y++) {
		int x0 = y == from_y ? from_x : 0;
		int x1 = y == to_y ? to_x : cols;

		if (x1 > cols) x1 = cols;
		if (x0 < x1) clear_cells(grid + y * cols + x0, x1 - x0);
		dirty[y] = 1;
	}
}

static void
select_rendition(void)
{
	int i;

	if (!nparams) nparams = 1, params[0] = 0;
	for (i = 0; i < nparams; i++) {
		int p = params[i];

		switch (p) {
		case 0:
			pen.attr = 0;
			pen.fg = pen.bg = COLOR_DEFAULT;
			break;
		case 1: pen.attr |= A_BOLD; break;
		case 3: pen.attr |= A_ITALIC; break;
		case 4: pen.attr |= A_UNDERLINE; break;
		case 7: pen.attr |= A_REVERSE; break;
		case 9: pen.attr |= A_STRIKE; break;
		case 22: pen.attr &= ~A_BOLD; break;
		case 23: pen.attr &= ~A_ITALIC; break;
		case 24: pen.attr &= ~A_UNDERLINE; break;
		case 27: pen.attr &= ~A_REVERSE; break;
		case 29: pen.attr &= ~A_STRIKE; break;
		case 39: pen.fg = COLOR_DEFAULT; break;
		case 49: pen.bg = COLOR_DEFAULT; break;
		case 38:
		case 48:
			if (i + 2 < nparams && params[i + 1] == 5) {
				unsigned short color = params[i + 2] & 255;

				if (p == 38) pen.fg = color; else pen.bg = color;
				i += 2;
			} else if (i + 4 < nparams && params[i + 1] == 2) {
				i += 4;	/* direct RGB: not sent in this setup */
			}
			break;
		default:
			if (p >= 30 && p <= 37) pen.fg = COLOR_16 + p - 30;
			else if (p >= 40 && p <= 47) pen.bg = COLOR_16 + p - 40;
			else if (p >= 90 && p <= 97) pen.fg = COLOR_16 + p - 90 + 8;
			else if (p >= 100 && p <= 107) pen.bg = COLOR_16 + p - 100 + 8;
			break;
		}
	}
}

static void
clamp_cursor(void)
{
	if (cur_x < 0) cur_x = 0;
	if (cur_x >= cols) cur_x = cols - 1;
	if (cur_y < 0) cur_y = 0;
	if (cur_y >= rows) cur_y = rows - 1;
}

static void
control_sequence(unsigned char final)
{
	if (csi_private) return;	/* modes such as ?47h, ?1000h, ?2004h */

	switch (final) {
	case 'H':
	case 'f':
		cur_y = param(0, 1) - 1;
		cur_x = param(1, 1) - 1;
		clamp_cursor();
		break;
	case 'A': cur_y -= param(0, 1); clamp_cursor(); break;
	case 'B': cur_y += param(0, 1); clamp_cursor(); break;
	case 'C': cur_x += param(0, 1); clamp_cursor(); break;
	case 'D': if (cur_x > cols - 1) cur_x = cols - 1;
		cur_x -= param(0, 1); clamp_cursor(); break;
	case 'G': cur_x = param(0, 1) - 1; clamp_cursor(); break;
	case 'd': cur_y = param(0, 1) - 1; clamp_cursor(); break;
	case 'J':
		switch (nparams ? params[0] : 0) {
		case 0: erase(cur_x, cur_y, cols, rows - 1); break;
		case 1: erase(0, 0, cur_x + 1, cur_y); break;
		default: erase(0, 0, cols, rows - 1); break;
		}
		break;
	case 'K':
		switch (nparams ? params[0] : 0) {
		case 0: erase(cur_x, cur_y, cols, cur_y); break;
		case 1: erase(0, cur_y, cur_x + 1, cur_y); break;
		default: erase(0, cur_y, cols, cur_y); break;
		}
		break;
	case 'm':
		select_rendition();
		break;
	case 's':
		saved_x = cur_x;
		saved_y = cur_y;
		break;
	case 'u':
		cur_x = saved_x;
		cur_y = saved_y;
		clamp_cursor();
		break;
	}
}

static void
output_byte(unsigned char ch)
{
	switch (state) {
	case S_ESC:
		state = S_TEXT;
		switch (ch) {
		case '[':
			state = S_CSI;
			nparams = 0;
			params[0] = 0;
			csi_private = 0;
			break;
		case ']':
			state = S_OSC;
			break;
		case '(':
		case ')':
			charset_slot = ch;
			state = S_CHARSET;
			break;
		case '7':
			saved_x = cur_x;
			saved_y = cur_y;
			break;
		case '8':
			cur_x = saved_x;
			cur_y = saved_y;
			clamp_cursor();
			break;
		}
		return;

	case S_CHARSET:
		if (charset_slot == '(')
			g0_graphics = (ch == '0');
		else
			g1_graphics = (ch == '0');
		state = S_TEXT;
		return;

	case S_CSI:
		if (ch >= '0' && ch <= '9') {
			if (!nparams) nparams = 1;
			if (params[nparams - 1] < 10000)
				params[nparams - 1] = params[nparams - 1] * 10 + ch - '0';
		} else if (ch == ';') {
			if (!nparams) nparams = 1;
			if (nparams < MAX_PARAMS) params[nparams++] = 0;
		} else if (ch >= '<' && ch <= '?') {
			csi_private = 1;
		} else if (ch >= 0x40 && ch <= 0x7E) {
			control_sequence(ch);
			state = S_TEXT;
		} else if (ch < 0x20 || ch > 0x7E) {
			state = S_TEXT;	/* malformed */
		}
		return;

	case S_OSC:
		/* Window titles: ignored. Ends with BEL or ESC \. */
		if (ch == 7) state = S_TEXT;
		else if (ch == 27) state = S_OSC_ESC;
		return;

	case S_OSC_ESC:
		state = ch == '\\' ? S_TEXT : S_OSC;
		return;

	case S_TEXT:
		break;
	}

	switch (ch) {
	case 27: state = S_ESC; break;
	case '\r': cur_x = 0; break;
	case '\n': line_feed(); break;
	case '\b': if (cur_x > 0) cur_x--; break;
	case '\t':
		cur_x = (cur_x + 8) & ~7;
		if (cur_x >= cols) cur_x = cols - 1;
		break;
	case 0x0E: shifted_out = 1; break;
	case 0x0F: shifted_out = 0; break;
	default:
		if (ch >= 0x20 && ch != 0x7F) put_char(ch);
		break;
	}
}

void
mac_console_output(const char *data, size_t len)
{
	if (ensure_grid()) return;
	while (len--) output_byte((unsigned char) *data++);
	draw_dirty();
}

/* Window */

static void
window_size_for(int c, int r, short *width, short *height)
{
	*width = MARGIN + c * cell_w + GROW_SIZE;
	*height = 2 * MARGIN + r * cell_h;
}

/* Fits the window to whole cells and resizes the grid to it. */
static void
fit_window(void)
{
	Rect *pr = &window->portRect;
	int c = (pr->right - pr->left - MARGIN - GROW_SIZE) / cell_w;
	int r = (pr->bottom - pr->top - 2 * MARGIN) / cell_h;
	short width, height;

	if (c < MIN_COLS) c = MIN_COLS;
	if (r < MIN_ROWS) r = MIN_ROWS;
	window_size_for(c, r, &width, &height);
	SizeWindow(window, width, height, true);
	InvalRect(&window->portRect);

	if (c != cols || r != rows) {
		if (!set_grid_size(c, r)) mac_terminal_resized();
	}
}

WindowPtr
console_create(void)
{
	FontInfo info;
	Rect bounds;
	short width, height;

	if (ensure_grid()) return NULL;

	/* Created hidden, then sized for the grid in Monaco 9. The font is
	 * set and measured in the window's own port: changing the Window
	 * Manager port's font would change the menu bar's for every
	 * application. */
	SetRect(&bounds, 0, 0, 100, 100);
	OffsetRect(&bounds, 10, GetMBarHeight() + 30);
	window = NewCWindow(NULL, &bounds, (ConstStr255Param) "\pELinks", false,
			    zoomDocProc, (WindowPtr) -1, true, 0);
	if (!window) return NULL;

	SetPort(window);
	TextFont(kFontIDMonaco);
	TextSize(FONT_SIZE);
	TextMode(srcOr);
	GetFontInfo(&info);
	cell_w = CharWidth('M');
	cell_h = info.ascent + info.descent + info.leading;
	ascent = info.ascent;

	window_size_for(cols, rows, &width, &height);
	SizeWindow(window, width, height, false);
	ShowWindow(window);
	return window;
}

void
console_dispose(void)
{
	if (window) {
		DisposeWindow(window);
		window = NULL;
	}
}

void
console_size(int *c, int *r, int *cw, int *ch)
{
	ensure_grid();
	*c = cols;
	*r = rows;
	*cw = cell_w;
	*ch = cell_h;
}

void
console_grow(Point where)
{
	Rect limits;
	short min_w, min_h;
	long size;

	window_size_for(MIN_COLS, MIN_ROWS, &min_w, &min_h);
	SetRect(&limits, min_w, min_h, 0x7FFF, 0x7FFF);
	size = GrowWindow(window, where, &limits);
	if (!size) return;
	SetPort(window);
	SizeWindow(window, LoWord(size), HiWord(size), true);
	fit_window();
}

void
console_zoom(Point where, short part)
{
	if (!TrackBox(window, where, part)) return;
	SetPort(window);
	EraseRect(&window->portRect);
	ZoomWindow(window, part, false);
	fit_window();

	/* Make the fitted size the zoomed one, so that the next click on
	 * the zoom box zooms back in. */
	if (part == inZoomOut) {
		WStateData **data = (WStateData **) ((WindowPeek) window)->dataHandle;
		Rect r = window->portRect;

		LocalToGlobal((Point *) &r.top);
		LocalToGlobal((Point *) &r.bottom);
		(**data).stdState = r;
	}
}

/* Input */

static void
feed(const char *s, int len)
{
	mac_console_input(s, len);
}

static void
feed_str(const char *s)
{
	feed(s, strlen(s));
}

static void
feed_mouse(int button, int x, int y, char final)
{
	char buf[32];
	char *p = buf;
	int v, i;
	int nums[3];

	nums[0] = button;
	nums[1] = x + 1;
	nums[2] = y + 1;
	*p++ = 27;
	*p++ = '[';
	*p++ = '<';
	for (i = 0; i < 3; i++) {
		char digits[8];
		int n = 0;

		v = nums[i];
		do {
			digits[n++] = '0' + v % 10;
			v /= 10;
		} while (v);
		while (n) *p++ = digits[--n];
		*p++ = i < 2 ? ';' : final;
	}
	feed(buf, p - buf);
}

static void
point_to_cell(Point local, int *x, int *y)
{
	*x = (local.h - MARGIN) / cell_w;
	*y = (local.v - MARGIN) / cell_h;
	if (local.h < MARGIN || *x < 0) *x = 0;
	if (local.v < MARGIN || *y < 0) *y = 0;
	if (*x >= cols) *x = cols - 1;
	if (*y >= rows) *y = rows - 1;
}

void
mac_console_mouse(int on)
{
	mouse_reporting = on;
	if (!on) tracking = 0;
}

void
console_click(const EventRecord *event)
{
	Point p = event->where;

	if (!mouse_reporting) return;
	SetPort(window);
	GlobalToLocal(&p);
	point_to_cell(p, &track_x, &track_y);
	/* Control-click is the right button (ELinks' context menu). */
	track_button = (event->modifiers & controlKey) ? 2 : 0;
	tracking = 1;
	feed_mouse(track_button, track_x, track_y, 'M');
}

int
console_tracking(void)
{
	return tracking;
}

void
console_track(void)
{
	Point p;
	int x, y;

	if (!tracking || !window) return;
	SetPort(window);
	GetMouse(&p);
	point_to_cell(p, &x, &y);
	if (x != track_x || y != track_y) {
		track_x = x;
		track_y = y;
		feed_mouse(track_button | 32, x, y, 'M');
	}
	if (!StillDown()) {
		tracking = 0;
		feed_mouse(track_button, x, y, 'm');
	}
}

void
console_mouse_up(const EventRecord *event)
{
	Point p = event->where;
	int x, y;

	if (!tracking) return;
	SetPort(window);
	GlobalToLocal(&p);
	point_to_cell(p, &x, &y);
	tracking = 0;
	feed_mouse(track_button, x, y, 'm');
}

void
console_key(const EventRecord *event)
{
	unsigned char ch = event->message & charCodeMask;
	unsigned char code = (event->message & keyCodeMask) >> 8;
	const char *seq = NULL;

	/* Keys are told apart by their key codes: arrows, Home and so on
	 * have character codes that are also control characters. */
	switch (code) {
	case 0x7E: seq = "\033[A"; break;	/* up */
	case 0x7D: seq = "\033[B"; break;	/* down */
	case 0x7C: seq = "\033[C"; break;	/* right */
	case 0x7B: seq = "\033[D"; break;	/* left */
	case 0x73: seq = "\033[1~"; break;	/* home */
	case 0x77: seq = "\033[4~"; break;	/* end */
	case 0x74: seq = "\033[5~"; break;	/* page up */
	case 0x79: seq = "\033[6~"; break;	/* page down */
	case 0x75: seq = "\033[3~"; break;	/* forward delete */
	case 0x72: seq = "\033[2~"; break;	/* help, where PCs have insert */
	case 0x7A: seq = "\033[11~"; break;	/* F1 */
	case 0x78: seq = "\033[12~"; break;	/* F2 */
	case 0x63: seq = "\033[13~"; break;	/* F3 */
	case 0x76: seq = "\033[14~"; break;	/* F4 */
	case 0x60: seq = "\033[15~"; break;	/* F5 */
	case 0x61: seq = "\033[17~"; break;	/* F6 */
	case 0x62: seq = "\033[18~"; break;	/* F7 */
	case 0x64: seq = "\033[19~"; break;	/* F8 */
	case 0x65: seq = "\033[20~"; break;	/* F9 */
	case 0x6D: seq = "\033[21~"; break;	/* F10 */
	case 0x67: seq = "\033[23~"; break;	/* F11 */
	case 0x6F: seq = "\033[24~"; break;	/* F12 */
	case 0x33: seq = "\177"; break;		/* delete: ELinks' backspace */
	case 0x4C: seq = "\r"; break;		/* enter */
	}
	if (seq)
		feed_str(seq);
	else
		feed((const char *) &ch, 1);
}

/* Clipboard */

void
console_copy(void)
{
	/* Ctrl-Insert: ELinks' copy-clipboard in fields and documents. */
	feed("\0\222", 2);
}

/* The TEXT scrap in a new Handle, or NULL. */
static Handle
get_scrap_text(void)
{
	Handle h = NewHandle(0);
	long offset;

	if (!h) return NULL;
	if (GetScrap(h, 'TEXT', &offset) <= 0) {
		DisposeHandle(h);
		return NULL;
	}
	return h;
}

void
console_paste(void)
{
	Handle h = get_scrap_text();
	long i, len;

	if (!h) return;
	len = GetHandleSize(h);
	HLock(h);
	/* Bracketed paste: ELinks inserts the text as typed text, and
	 * Return does not submit forms. Escapes could end it early. */
	feed_str("\033[200~");
	for (i = 0; i < len; i++) {
		char c = (*h)[i];

		if (c != 27) feed(&c, 1);
	}
	feed_str("\033[201~");
	HUnlock(h);
	DisposeHandle(h);
}

char *
mac_clipboard_get(void)
{
	Handle h = get_scrap_text();
	long i, len;
	char *text;

	if (!h) return NULL;
	len = GetHandleSize(h);
	text = malloc(len + 1);
	if (text) {
		for (i = 0; i < len; i++) {
			char c = (*h)[i];

			text[i] = c == '\r' ? '\n' : c;
		}
		text[len] = '\0';
	}
	DisposeHandle(h);
	return text;
}

void
mac_clipboard_set(const char *text)
{
	long len = strlen(text);
	char *buf = malloc(len ? len : 1);
	long i;

	if (!buf) return;
	for (i = 0; i < len; i++)
		buf[i] = text[i] == '\n' ? '\r' : text[i];
	ZeroScrap();
	PutScrap(len, 'TEXT', buf);
	free(buf);
}
