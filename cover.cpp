// =============================================================================
// Box-art cover overlay implementation (custom feature, NOT upstream MiSTer).
//
// Self-contained: the whole feature lives here. Upstream files only carry tiny
// "COVER HOOK" call sites (see cover.h). This file is picked up automatically by
// the Makefile ($(wildcard *.cpp)), so adding it needs no Makefile change.
//
// How it works:
//  - The menu calls cover_on_select() with the highlighted entry. We resolve a
//    /media/fat/covers/<core>/<rom>.(png|jpg) path and hand it to a background
//    worker thread (disk load + imlib render are slow; never block the UI).
//  - The worker composes a full-screen frame (opaque black + the cover card)
//    into the OFF-SCREEN framebuffer page, then asks for a page flip.
//  - cover_flip() runs on the main thread, waits for vblank, and switches the
//    FPGA to the freshly rendered page (tear-free, no scaler-geometry glitch).
//  - The HPS framebuffer REPLACES core video (no alpha blending over the core),
//    so the background is always opaque black while a cover is shown.
// =============================================================================

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>   // strcasecmp
#include <stdint.h>
#include <stdarg.h>
#include <ctype.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <linux/fb.h>
#include <dirent.h>    // opendir/readdir for the cover-folder listing cache

#include <atomic>
#include <thread>
#include <mutex>
#include <string>
#include <chrono>
#include <condition_variable>
#include <set>

#include "lib/imlib2/Imlib2.h"
#include "cover.h"
#include "video.h"     // video_fb_enable, video_get_fb_*
#include "user_io.h"   // is_menu(), CoreName2
#include "file_io.h"   // FileExists()
#include "scaler.h"
#include "frontend/frontend.h" // fe_active()

// --- Bridge to the framebuffer internals owned by video.cpp -----------------
// Lets the rendering code below read the live framebuffer base/size without
// duplicating video.cpp's private state.
#define fb_base   (video_get_fb_base())
#define fb_width  (video_get_fb_width())
#define fb_height (video_get_fb_height())
#define FB_SIZE   (video_get_fb_size())

// --- Feature toggles ---------------------------------------------------------
// Per-core wallpaper background behind the cover. Set to true to enable.
static const bool COVER_WALLPAPER_ENABLED = false;

// CRT only: fraction of the screen HEIGHT the full-screen cover is allowed to use,
// in percent. Kept below 100 so the top/bottom of the cover don't fall into the
// CRT's overscan (cut off by the tube). ~90 keeps a safe margin top and bottom.
static const int COVER_CRT_H_PCT = 90;

// --- Cross-thread state ------------------------------------------------------
static std::atomic<int> cover_active_page{0};  // FB page the FPGA currently shows (0=none)
static std::atomic<int> cover_pending_flip{0}; // page the main thread should flip to (0=none)

static Imlib_Image g_wp_snapshot = 0;
static std::mutex  g_render_mutex;

// True while the MAIN MENU is highlighting an arcade (.mra). It lets the normal core
// overlay machinery (worker composes off-screen → cover_flip just FLIPS = fluid) run
// inside the menu; the is_menu() guards check it. When it goes false (moved off an
// arcade) cover_hide() repaints the menu wallpaper. Set on the input thread only.
static bool g_ext_arcade = false;


// --- Selection dedup state (file scope so it can be invalidated on hide/reset) ---
// Without invalidation, reopening the OSD with the cursor still on the same game
// would match last_checked_item / last_loaded_cover and skip re-queuing — so the
// cover would not reappear until the user moved the cursor away and back.
static char last_checked_item[256] = "";
static char last_resolved_cover[1024] = "";
static char last_clean_name[256] = "";
static char last_loaded_cover[1024] = "";
static bool cover_need_render = false; // force a draw on the next selection (paints the wallpaper)

static void cover_forget()
{
	last_checked_item[0] = 0;
	last_resolved_cover[0] = 0;
	last_clean_name[0] = 0;
	last_loaded_cover[0] = 0;
	// Force the next cover_on_select to render even if the item has no cover, so the
	// wallpaper background shows immediately on opening the OSD (not only once the
	// cursor lands on a game that has box art).
	cover_need_render = true;
}

static void cover_log(const char *fmt, ...)
{
	FILE *f = fopen("/tmp/cover.log", "a");
	if (f)
	{
		va_list args;
		va_start(args, fmt);
		vfprintf(f, fmt, args);
		va_end(args);
		fclose(f);
	}
}

// --- Compact 8x8 bitmap font (ASCII 32..127) for the game name --------------
static const unsigned char boot_font[96][8] =
{
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },  // SPACE
	{ 0x18, 0x18, 0x18, 0x18, 0x18, 0x00, 0x18, 0x00 },  // !
	{ 0x6C, 0x6C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },  // "
	{ 0x6C, 0x6C, 0xFE, 0x6C, 0xFE, 0x6C, 0x6C, 0x00 },  // #
	{ 0x18, 0x3E, 0x60, 0x3C, 0x06, 0x7C, 0x18, 0x00 },  // $
	{ 0x00, 0x66, 0xAC, 0xD8, 0x36, 0x6A, 0xCC, 0x00 },  // %
	{ 0x38, 0x6C, 0x68, 0x76, 0xDC, 0xCE, 0x7B, 0x00 },  // &
	{ 0x18, 0x18, 0x30, 0x00, 0x00, 0x00, 0x00, 0x00 },  // '
	{ 0x0C, 0x18, 0x30, 0x30, 0x30, 0x18, 0x0C, 0x00 },  // (
	{ 0x30, 0x18, 0x0C, 0x0C, 0x0C, 0x18, 0x30, 0x00 },  // )
	{ 0x00, 0x66, 0x3C, 0xFF, 0x3C, 0x66, 0x00, 0x00 },  // *
	{ 0x00, 0x18, 0x18, 0x7E, 0x18, 0x18, 0x00, 0x00 },  // +
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x18, 0x18, 0x30 },  // ,
	{ 0x00, 0x00, 0x00, 0x7E, 0x00, 0x00, 0x00, 0x00 },  // -
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x18, 0x18, 0x00 },  // .
	{ 0x03, 0x06, 0x0C, 0x18, 0x30, 0x60, 0xC0, 0x00 },  // /
	{ 0x3C, 0x66, 0x6E, 0x7E, 0x76, 0x66, 0x3C, 0x00 },  // 0
	{ 0x18, 0x38, 0x78, 0x18, 0x18, 0x18, 0x18, 0x00 },  // 1
	{ 0x3C, 0x66, 0x06, 0x0C, 0x18, 0x30, 0x7E, 0x00 },  // 2
	{ 0x3C, 0x66, 0x06, 0x1C, 0x06, 0x66, 0x3C, 0x00 },  // 3
	{ 0x1C, 0x3C, 0x6C, 0xCC, 0xFE, 0x0C, 0x0C, 0x00 },  // 4
	{ 0x7E, 0x60, 0x7C, 0x06, 0x06, 0x66, 0x3C, 0x00 },  // 5
	{ 0x1C, 0x30, 0x60, 0x7C, 0x66, 0x66, 0x3C, 0x00 },  // 6
	{ 0x7E, 0x06, 0x06, 0x0C, 0x18, 0x18, 0x18, 0x00 },  // 7
	{ 0x3C, 0x66, 0x66, 0x3C, 0x66, 0x66, 0x3C, 0x00 },  // 8
	{ 0x3C, 0x66, 0x66, 0x3E, 0x06, 0x0C, 0x38, 0x00 },  // 9
	{ 0x00, 0x18, 0x18, 0x00, 0x00, 0x18, 0x18, 0x00 },  // :
	{ 0x00, 0x18, 0x18, 0x00, 0x00, 0x18, 0x18, 0x30 },  // ;
	{ 0x00, 0x06, 0x18, 0x60, 0x18, 0x06, 0x00, 0x00 },  // <
	{ 0x00, 0x00, 0x7E, 0x00, 0x7E, 0x00, 0x00, 0x00 },  // =
	{ 0x00, 0x60, 0x18, 0x06, 0x18, 0x60, 0x00, 0x00 },  // >
	{ 0x3C, 0x66, 0x06, 0x0C, 0x18, 0x00, 0x18, 0x00 },  // ?
	{ 0x7C, 0xC6, 0xDE, 0xD6, 0xDE, 0xC0, 0x78, 0x00 },  // @
	{ 0x3C, 0x66, 0x66, 0x7E, 0x66, 0x66, 0x66, 0x00 },  // A
	{ 0x7C, 0x66, 0x66, 0x7C, 0x66, 0x66, 0x7C, 0x00 },  // B
	{ 0x1E, 0x30, 0x60, 0x60, 0x60, 0x30, 0x1E, 0x00 },  // C
	{ 0x78, 0x6C, 0x66, 0x66, 0x66, 0x6C, 0x78, 0x00 },  // D
	{ 0x7E, 0x60, 0x60, 0x78, 0x60, 0x60, 0x7E, 0x00 },  // E
	{ 0x7E, 0x60, 0x60, 0x78, 0x60, 0x60, 0x60, 0x00 },  // F
	{ 0x3C, 0x66, 0x60, 0x6E, 0x66, 0x66, 0x3E, 0x00 },  // G
	{ 0x66, 0x66, 0x66, 0x7E, 0x66, 0x66, 0x66, 0x00 },  // H
	{ 0x3C, 0x18, 0x18, 0x18, 0x18, 0x18, 0x3C, 0x00 },  // I
	{ 0x06, 0x06, 0x06, 0x06, 0x06, 0x66, 0x3C, 0x00 },  // J
	{ 0xC6, 0xCC, 0xD8, 0xF0, 0xD8, 0xCC, 0xC6, 0x00 },  // K
	{ 0x60, 0x60, 0x60, 0x60, 0x60, 0x60, 0x7E, 0x00 },  // L
	{ 0xC6, 0xEE, 0xFE, 0xD6, 0xC6, 0xC6, 0xC6, 0x00 },  // M
	{ 0xC6, 0xE6, 0xF6, 0xDE, 0xCE, 0xC6, 0xC6, 0x00 },  // N
	{ 0x3C, 0x66, 0x66, 0x66, 0x66, 0x66, 0x3C, 0x00 },  // O
	{ 0x7C, 0x66, 0x66, 0x7C, 0x60, 0x60, 0x60, 0x00 },  // P
	{ 0x78, 0xCC, 0xCC, 0xCC, 0xCC, 0xDC, 0x7E, 0x00 },  // Q
	{ 0x7C, 0x66, 0x66, 0x7C, 0x6C, 0x66, 0x66, 0x00 },  // R
	{ 0x3C, 0x66, 0x70, 0x3C, 0x0E, 0x66, 0x3C, 0x00 },  // S
	{ 0x7E, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x00 },  // T
	{ 0x66, 0x66, 0x66, 0x66, 0x66, 0x66, 0x3C, 0x00 },  // U
	{ 0x66, 0x66, 0x66, 0x66, 0x3C, 0x3C, 0x18, 0x00 },  // V
	{ 0xC6, 0xC6, 0xC6, 0xD6, 0xFE, 0xEE, 0xC6, 0x00 },  // W
	{ 0xC3, 0x66, 0x3C, 0x18, 0x3C, 0x66, 0xC3, 0x00 },  // X
	{ 0xC3, 0x66, 0x3C, 0x18, 0x18, 0x18, 0x18, 0x00 },  // Y
	{ 0xFE, 0x0C, 0x18, 0x30, 0x60, 0xC0, 0xFE, 0x00 },  // Z
	{ 0x3C, 0x30, 0x30, 0x30, 0x30, 0x30, 0x3C, 0x00 },  // [
	{ 0xC0, 0x60, 0x30, 0x18, 0x0C, 0x06, 0x03, 0x00 },  // backslash
	{ 0x3C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x3C, 0x00 },  // ]
	{ 0x10, 0x38, 0x6C, 0xC6, 0x00, 0x00, 0x00, 0x00 },  // ^
	{ 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFE },  // _
	{ 0x18, 0x18, 0x0C, 0x00, 0x00, 0x00, 0x00, 0x00 },  // `
	{ 0x00, 0x00, 0x3C, 0x06, 0x3E, 0x66, 0x3E, 0x00 },  // a
	{ 0x60, 0x60, 0x7C, 0x66, 0x66, 0x66, 0x7C, 0x00 },  // b
	{ 0x00, 0x00, 0x3C, 0x60, 0x60, 0x60, 0x3C, 0x00 },  // c
	{ 0x06, 0x06, 0x3E, 0x66, 0x66, 0x66, 0x3E, 0x00 },  // d
	{ 0x00, 0x00, 0x3C, 0x66, 0x7E, 0x60, 0x3C, 0x00 },  // e
	{ 0x1C, 0x30, 0x7C, 0x30, 0x30, 0x30, 0x30, 0x00 },  // f
	{ 0x00, 0x00, 0x3E, 0x66, 0x66, 0x3E, 0x06, 0x3C },  // g
	{ 0x60, 0x60, 0x7C, 0x66, 0x66, 0x66, 0x66, 0x00 },  // h
	{ 0x18, 0x00, 0x18, 0x18, 0x18, 0x18, 0x0C, 0x00 },  // i
	{ 0x0C, 0x00, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x78 },  // j
	{ 0x60, 0x60, 0x66, 0x6C, 0x78, 0x6C, 0x66, 0x00 },  // k
	{ 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x0C, 0x00 },  // l
	{ 0x00, 0x00, 0xEC, 0xFE, 0xD6, 0xC6, 0xC6, 0x00 },  // m
	{ 0x00, 0x00, 0x7C, 0x66, 0x66, 0x66, 0x66, 0x00 },  // n
	{ 0x00, 0x00, 0x3C, 0x66, 0x66, 0x66, 0x3C, 0x00 },  // o
	{ 0x00, 0x00, 0x7C, 0x66, 0x66, 0x7C, 0x60, 0x60 },  // p
	{ 0x00, 0x00, 0x3E, 0x66, 0x66, 0x3E, 0x06, 0x06 },  // q
	{ 0x00, 0x00, 0x7C, 0x66, 0x60, 0x60, 0x60, 0x00 },  // r
	{ 0x00, 0x00, 0x3C, 0x60, 0x3C, 0x06, 0x7C, 0x00 },  // s
	{ 0x30, 0x30, 0x7C, 0x30, 0x30, 0x30, 0x1C, 0x00 },  // t
	{ 0x00, 0x00, 0x66, 0x66, 0x66, 0x66, 0x3E, 0x00 },  // u
	{ 0x00, 0x00, 0x66, 0x66, 0x66, 0x3C, 0x18, 0x00 },  // v
	{ 0x00, 0x00, 0xC6, 0xC6, 0xD6, 0xFE, 0x6C, 0x00 },  // w
	{ 0x00, 0x00, 0xC6, 0x6C, 0x38, 0x6C, 0xC6, 0x00 },  // x
	{ 0x00, 0x00, 0x66, 0x66, 0x66, 0x3C, 0x18, 0x30 },  // y
	{ 0x00, 0x00, 0x7E, 0x0C, 0x18, 0x30, 0x7E, 0x00 },  // z
	{ 0x0E, 0x18, 0x18, 0x70, 0x18, 0x18, 0x0E, 0x00 },  // {
	{ 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x00 },  // |
	{ 0x70, 0x18, 0x18, 0x0E, 0x18, 0x18, 0x70, 0x00 },  // }
	{ 0x72, 0x9C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },  // ~
	{ 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0xFE, 0x00 }   // DEL
};

// Draw a string with the bitmap font into the current imlib image, at scale 'scale'.
// Color must be set by the caller via imlib_context_set_color before calling.
static void draw_string(int start_x, int start_y, const char *str, int scale)
{
	if (!str) return;
	int x = start_x;
	while (*str)
	{
		unsigned char c = (unsigned char)*str;
		if (c >= 32 && c < 128)
		{
			const unsigned char *glyph = boot_font[c - 32];
			for (int row = 0; row < 8; row++)
			{
				unsigned char bits = glyph[row];
				for (int col = 0; col < 8; col++)
				{
					if (bits & (0x80 >> col))
						imlib_image_fill_rectangle(x + col * scale, start_y + row * scale, scale, scale);
				}
			}
		}
		x += 8 * scale;
		str++;
	}
}

static void get_card_coords(int &dest_x, int &dest_y, int &dest_w, int &dest_h, int &card_x, int &card_y, int &card_w, int &card_h)
{
	if (fb_width > 1280) // 1080p (FHD) — HDMI
	{
		dest_w = 416;                        // 320 +30%
		dest_h = 546;                        // 420 +30%
		dest_x = fb_width - dest_w - 60;     // still flush to the right margin
		dest_y = 227;                        // re-centered so it grows symmetrically (was 290)
	}
	else if (fb_height >= 400) // 720p and similar — HDMI
	{
		dest_w = 286;                        // 220 +30%
		dest_h = 364;                        // 280 +30%
		dest_x = fb_width - dest_w - 30;     // still flush to the right margin
		dest_y = 118;                        // re-centered so it grows symmetrically (was 160)
	}
	else // CRT / low-res (240p, 288p, etc.): render the cover FULL-SCREEN.
	{
		// On a CRT the usable resolution is tiny and hard-capped by the scanline
		// count, so a small card just has too few pixels to ever look good. Instead
		// we use the WHOLE screen as the canvas — exactly like the menu wallpaper —
		// and let the OSD file list float on top. The cover is fitted to (most of)
		// the height — the most definition the CRT can physically show; the aspect-
		// fit in cover_draw_internal keeps a portrait cover centered with black side
		// bars, so nothing is stretched.
		dest_w = fb_width;
		dest_h = (fb_height * COVER_CRT_H_PCT) / 100; // <100% keeps it out of overscan
		dest_x = 0;
		dest_y = (fb_height - dest_h) / 2;            // centered vertically (equal top/bottom margin)
	}

	// Make card bounds tightly wrap the dest bounds since the external dark card background is removed.
	card_x = dest_x - 4;
	card_y = dest_y - 4;
	card_w = dest_w + 8;
	card_h = dest_h + 8;
}

static bool is_bios_or_system(const char *name)
{
	if (!name || !name[0]) return false;
	std::string n = name;
	for (auto &c : n) c = tolower(c);
	if (n.find("bios") != std::string::npos) return true;
	if (n.find("boot") != std::string::npos) return true;
	if (n.find("scph") != std::string::npos) return true;
	if (n.find("kickstart") != std::string::npos) return true;
	if (n.find("firmware") != std::string::npos) return true;
	return false;
}

// --- Framebuffer pages (wrap the two HPS framebuffer pages in DDR) ----------
static Imlib_Image g_bg1 = 0, g_bg2 = 0;

// --- Per-core wallpaper cache (background behind the cover card) -------------
// Looks for /media/fat/covers/Wallpapers/<core>.png|jpg, decodes it AND pre-scales
// it to the exact framebuffer size ONCE. Each cover render then does a 1:1 copy
// (no per-frame scaling), so scrolling the game list stays fast. Reloaded only
// when the core or the framebuffer resolution changes.
static Imlib_Image g_wp_scaled = 0;        // wallpaper already scaled to fb_width x fb_height
static char        g_wp_core[256] = "";    // core the cached wallpaper belongs to
static int         g_wp_w = 0, g_wp_h = 0; // fb size it was scaled for

static Imlib_Image capture_game_screen_as_wallpaper()
{
	mister_scaler *ms = mister_scaler_init();
	if (!ms)
	{
		cover_log("[COVER DEBUG] capture_game_screen_as_wallpaper: mister_scaler_init failed\n");
		return 0;
	}

	int w = ms->width;
	int h = ms->height;
	if (w <= 0 || h <= 0 || fb_width <= 0 || fb_height <= 0)
	{
		mister_scaler_free(ms);
		return 0;
	}

	size_t needed = (size_t)w * h * 4;
	unsigned char *buf = (unsigned char *)malloc(needed);
	if (!buf)
	{
		mister_scaler_free(ms);
		return 0;
	}

	cover_log("[COVER DEBUG] capture_game_screen_as_wallpaper: capturing %dx%d to fb %dx%d\n", w, h, fb_width, fb_height);
	mister_scaler_read(ms, buf, ARGB32);
	mister_scaler_free(ms);

	Imlib_Image raw = imlib_create_image_using_data(w, h, (uint32_t *)buf);
	if (!raw)
	{
		free(buf);
		return 0;
	}

	imlib_context_set_image(raw);
	Imlib_Image scaled = imlib_create_cropped_scaled_image(0, 0, w, h, fb_width, fb_height);

	// Free raw image. Since it was created using using_data, we must free 'buf' manually after.
	imlib_free_image();
	free(buf);

	if (scaled)
	{
		// Darken the background (60% opaque black tint)
		imlib_context_set_image(scaled);
		imlib_context_set_blend(1);
		imlib_context_set_color(0, 0, 0, 160);
		imlib_image_fill_rectangle(0, 0, fb_width, fb_height);
	}

	return scaled;
}

static void cover_free_snapshot()
{
	if (g_wp_snapshot)
	{
		imlib_context_set_image(g_wp_snapshot);
		imlib_free_image();
		g_wp_snapshot = 0;
	}
}

static Imlib_Image cover_get_wallpaper()
{
	if (g_wp_snapshot) return g_wp_snapshot;

	if (!COVER_WALLPAPER_ENABLED) return 0; // wallpaper disabled → cover uses black background

	const char *core = CoreName2;
	if (!core || !core[0]) core = "Menu";

	if (strcmp(core, g_wp_core) != 0 || g_wp_w != fb_width || g_wp_h != fb_height)
	{
		strncpy(g_wp_core, core, sizeof(g_wp_core) - 1);
		g_wp_core[sizeof(g_wp_core) - 1] = 0;
		g_wp_w = fb_width;
		g_wp_h = fb_height;

		if (g_wp_scaled)
		{
			imlib_context_set_image(g_wp_scaled);
			imlib_free_image();
			g_wp_scaled = 0;
		}

		char wp_png[1024], wp_jpg[1024];
		snprintf(wp_png, sizeof(wp_png), "/media/fat/covers/Wallpapers/%s.png", core);
		snprintf(wp_jpg, sizeof(wp_jpg), "/media/fat/covers/Wallpapers/%s.jpg", core);

		Imlib_Load_Error err = IMLIB_LOAD_ERROR_NONE;
		Imlib_Image raw = 0;
		if (FileExists(wp_png)) raw = imlib_load_image_with_error_return(wp_png, &err);
		else if (FileExists(wp_jpg)) raw = imlib_load_image_with_error_return(wp_jpg, &err);

		if (raw && fb_width > 0 && fb_height > 0)
		{
			imlib_context_set_image(raw);
			int rw = imlib_image_get_width();
			int rh = imlib_image_get_height();

			g_wp_scaled = imlib_create_image(fb_width, fb_height); // normal RAM (cached)
			if (g_wp_scaled)
			{
				imlib_context_set_image(g_wp_scaled);
				imlib_context_set_blend(0);
				imlib_context_set_anti_alias(1); // smooth scaling of the wallpaper
				imlib_blend_image_onto_image(raw, 0, 0, 0, rw, rh, 0, 0, fb_width, fb_height);
			}
			imlib_context_set_image(raw);
			imlib_free_image();
		}
	}
	return g_wp_scaled;
}

// --- Per-page "background baked" tracking -----------------------------------
// Each framebuffer page gets the full-screen background written ONCE per core/res
// (expensive 8MB write). After that, every cursor move only repaints the small
// card "dirty rect", which is what keeps scrolling fast.
static char g_baked_core[256] = "";
static int  g_baked_w = 0, g_baked_h = 0;
static bool g_page_baked[3] = { false, false, false }; // indices 1 and 2

static void cover_ensure_pages()
{
	if (fb_base && fb_width > 0 && fb_height > 0)
	{
		if (!g_bg1)
		{
			g_bg1 = imlib_create_image_using_data(fb_width, fb_height, (uint32_t*)(fb_base + (FB_SIZE * 1)));
		}
		if (!g_bg2)
		{
			g_bg2 = imlib_create_image_using_data(fb_width, fb_height, (uint32_t*)(fb_base + (FB_SIZE * 2)));
		}
	}
}

// Background thread asks for a flip; main thread (cover_flip) performs it.
static void cover_request_flip(int target_page)
{
	cover_pending_flip.store(target_page, std::memory_order_release);
}

void cover_flip()
{
	if (fe_active()) return; // the frontend shows the artwork itself

	// Only operate inside a core's OSD (cover mode). In the main MENU core the
	// file browser also calls this every frame via ScrollLongName — without this
	// guard the first-activation block below would blank page 1 and force
	// video_fb_enable(1,1), destroying the menu wallpaper.
	if (is_menu() && !g_ext_arcade) return; // runs in the menu only for an active arcade cover

	cover_ensure_pages();

	// 1. Lock the FPGA display onto an initial page once.
	if (cover_active_page.load(std::memory_order_acquire) == 0)
	{
		if (g_bg1 && g_bg2)
		{
			// Blank BOTH off-screen pages to opaque black BEFORE enabling the
			// framebuffer. Page 1 is what we are about to show, page 2 is where the
			// worker will render the next cover into. Clearing both kills two
			// artifacts on (re)entry:
			//   - the *stale* cover from a previous OSD visit still sitting baked in
			//     a page (the "last game lingers for ~1s" bug), and
			//   - the white/garbage flash from uninitialized DDR or a half-painted
			//     page being shown for a frame during the scaler switch.
			imlib_context_set_blend(0);
			if (g_wp_snapshot)
			{
				imlib_context_set_image(g_bg1);
				imlib_blend_image_onto_image(g_wp_snapshot, 0, 0, 0, fb_width, fb_height, 0, 0, fb_width, fb_height);
				imlib_context_set_image(g_bg2);
				imlib_blend_image_onto_image(g_wp_snapshot, 0, 0, 0, fb_width, fb_height, 0, 0, fb_width, fb_height);
			}
			else
			{
				imlib_context_set_color(0, 0, 0, 255);
				imlib_context_set_image(g_bg1);
				imlib_image_fill_rectangle(0, 0, fb_width, fb_height);
				imlib_context_set_image(g_bg2);
				imlib_image_fill_rectangle(0, 0, fb_width, fb_height);
			}

			// Both pages now hold the correct background. With no
			// wallpaper that IS the final background, so leave them marked baked and
			// let the worker take the fast path (repaint only the card dirty-rect) —
			// this makes the new cover appear quickly instead of after a full 8MB
			// re-bake. With a wallpaper we must force a full re-bake so it composites.
			bool baked = !COVER_WALLPAPER_ENABLED || (g_wp_snapshot != 0);
			g_page_baked[1] = baked;
			g_page_baked[2] = baked;
		}

		// Wait for vblank and ONLY THEN flip the scaler onto our (already-black)
		// page. Doing the heavy 16MB blank above first and aligning the actual
		// enable to vblank keeps the geometry switch from showing a white frame.
		int fd = open("/dev/fb0", O_RDWR | O_CLOEXEC);
		if (fd >= 0)
		{
			int zero = 0;
			ioctl(fd, FBIO_WAITFORVSYNC, &zero);
			close(fd);
		}
		video_fb_enable(1, 1);
		cover_active_page.store(1, std::memory_order_release);
	}

	// 2. Main-thread flip strictly synchronized with VSYNC to prevent tearing.
	int pending = cover_pending_flip.exchange(0, std::memory_order_acq_rel);
	if (pending != 0)
	{
		int fd = open("/dev/fb0", O_RDWR | O_CLOEXEC);
		if (fd >= 0)
		{
			int zero = 0;
			ioctl(fd, FBIO_WAITFORVSYNC, &zero);
			close(fd);
		}
		video_fb_enable(1, pending);
		cover_active_page.store(pending, std::memory_order_release);
	}
}

void cover_hide()
{
	// Drop any queued flip so it can't re-enable the framebuffer after we disable it.
	cover_pending_flip.store(0, std::memory_order_release);

	// Stop the worker from composing any more arcade covers. Set BEFORE we take
	// g_render_mutex below, so that lock waits out any in-flight worker render and any
	// later wake-up early-returns — then video_menu_bg's imlib can't race the worker.
	const bool was_ext = g_ext_arcade;
	g_ext_arcade = false;

	if (cover_active_page.load(std::memory_order_acquire) != 0)
	{
		cover_active_page.store(0, std::memory_order_release);
		// Only meaningful for cores (is_menu() handles its own wallpaper framebuffer).
		if (!is_menu())
		{
			// Switch back to core video on a vblank boundary so the scaler doesn't
			// flash a white frame as it changes geometry.
			int fd = open("/dev/fb0", O_RDWR | O_CLOEXEC);
			if (fd >= 0)
			{
				int zero = 0;
				ioctl(fd, FBIO_WAITFORVSYNC, &zero);
				close(fd);
			}
			video_fb_enable(0);
		}
	}

	{
		std::lock_guard<std::mutex> lock(g_render_mutex); // also waits out any in-flight render
		cover_free_snapshot();
	}

	// External menu: the overlay was presenting a cover page over the menu's pages.
	// Redraw the wallpaper and re-present it (video_menu_bg ends with the menu fb
	// override), so the cover is replaced by the wallpaper cleanly. Safe now: the
	// worker can no longer be doing imlib (g_ext_arcade is false).
	if (was_ext && is_menu()) video_menu_bg(user_io_status_get("[3:1]"));

	// Forget the last selection so reopening the OSD on the same game re-draws it.
	cover_forget();
}

void cover_reset()
{
	cover_pending_flip.store(0, std::memory_order_release);
	cover_active_page.store(0, std::memory_order_release);
	{
		std::lock_guard<std::mutex> lock(g_render_mutex);
		cover_free_snapshot();
	}
	cover_forget();
}

// --- High-quality downscale for box art on low-res displays ------------------
// imlib's smooth scaler is bilinear: shrinking a detailed cover to ~100px (a CRT
// card) it samples only a 2x2 block per output pixel, so it both BLURS edges and
// leaves jaggies/shimmer ("borrada/serrilhada") on a low-res screen. We instead
// do an AREA-AVERAGE (box filter): every destination pixel is the mean of ALL
// the source pixels it covers. That is the crispest *clean* downscale possible —
// no bilinear smear, no nearest-neighbour aliasing — which is exactly what reads
// well on a CRT. Computed in plain C so it does not depend on imlib's (opaque,
// prebuilt) resampler behaviour. Returns a NEW dst_w x dst_h image the caller
// must free, or 0 when this is not a pure shrink (caller falls back to imlib).
static Imlib_Image cover_box_downscale(Imlib_Image src, int sw, int sh, int dst_w, int dst_h)
{
	if (sw < 1 || sh < 1 || dst_w < 1 || dst_h < 1) return 0;
	// Box averaging only applies when shrinking in BOTH axes. For upscale / 1:1
	// (e.g. a small cover on a big HDMI card) bail and let imlib smooth-scale.
	if (dst_w >= sw || dst_h >= sh) return 0;

	imlib_context_set_image(src);
	DATA32 *sp = imlib_image_get_data_for_reading_only();
	if (!sp) return 0;

	Imlib_Image out = imlib_create_image(dst_w, dst_h);
	if (!out)
	{
		imlib_image_put_back_data(sp); // context still 'src'
		return 0;
	}

	imlib_context_set_image(out);
	imlib_image_set_has_alpha(1);
	DATA32 *dp = imlib_image_get_data();
	if (!dp)
	{
		imlib_free_image();            // frees 'out' (current context)
		imlib_context_set_image(src);
		imlib_image_put_back_data(sp);
		return 0;
	}

	for (int dy = 0; dy < dst_h; dy++)
	{
		int sy0 = (int)(((long long)dy * sh) / dst_h);
		int sy1 = (int)(((long long)(dy + 1) * sh) / dst_h);
		if (sy1 <= sy0) sy1 = sy0 + 1;
		if (sy1 > sh) sy1 = sh;

		for (int dx = 0; dx < dst_w; dx++)
		{
			int sx0 = (int)(((long long)dx * sw) / dst_w);
			int sx1 = (int)(((long long)(dx + 1) * sw) / dst_w);
			if (sx1 <= sx0) sx1 = sx0 + 1;
			if (sx1 > sw) sx1 = sw;

			unsigned int aa = 0, rr = 0, gg = 0, bb = 0, cnt = 0;
			for (int y = sy0; y < sy1; y++)
			{
				const DATA32 *row = sp + (size_t)y * sw;
				for (int x = sx0; x < sx1; x++)
				{
					DATA32 p = row[x];
					aa += (p >> 24) & 0xff;
					rr += (p >> 16) & 0xff;
					gg += (p >> 8)  & 0xff;
					bb +=  p        & 0xff;
					cnt++;
				}
			}
			if (!cnt) cnt = 1;
			dp[(size_t)dy * dst_w + dx] =
				((aa / cnt) << 24) | ((rr / cnt) << 16) | ((gg / cnt) << 8) | (bb / cnt);
		}
	}

	imlib_image_put_back_data(dp);     // context 'out' — commit averaged pixels
	imlib_context_set_image(src);
	imlib_image_put_back_data(sp);     // release source
	return out;
}

// Render a cover frame to the off-screen page (runs on the worker thread).
static void cover_draw_internal(const char *cover_path, const char *game_name)
{
	// Bail out if we're back in the main MENU core. This runs on the background
	// worker thread, which may pick up a request queued just before leaving a
	// core's OSD. imlib2 uses a non-thread-safe global context; rendering here
	// while the main thread draws the menu wallpaper corrupts both.
	if (is_menu() && !g_ext_arcade) return; // runs in the menu only for an active arcade cover

	cover_log("[COVER DEBUG] cover_draw_internal: START path='%s', name='%s'\n",
		cover_path ? cover_path : "NULL", game_name ? game_name : "NULL");

	Imlib_Image cover = NULL;
	if (cover_path && cover_path[0])
	{
		Imlib_Load_Error error = IMLIB_LOAD_ERROR_NONE;
		cover = imlib_load_image_with_error_return(cover_path, &error);
	}

	cover_ensure_pages();
	if (!g_bg1 || !g_bg2)
	{
		if (cover) { imlib_context_set_image(cover); imlib_free_image(); }
		return;
	}

	int active = cover_active_page.load(std::memory_order_acquire);
	// Render to the off-screen page. active==0 (first entry) maps to page 2 so it
	// never collides with the first-activation step in cover_flip, which blanks
	// and locks page 1; otherwise the first cover could be erased by that blank.
	int target_page = (active == 2) ? 1 : 2;
	Imlib_Image target_img = (target_page == 1) ? g_bg1 : g_bg2;

	// Card geometry, and the per-frame "dirty rect" we must repaint (card + name).
	int dest_x, dest_y, dest_w, dest_h, card_x, card_y, card_w, card_h;
	get_card_coords(dest_x, dest_y, dest_w, dest_h, card_x, card_y, card_w, card_h);

	int name_scale = (fb_width > 1280) ? 2 : 1;
	int dirty_x = card_x;
	int dirty_y = card_y;
	int dirty_w = card_w;
	int dirty_h = (dest_y + dest_h + 10 + 8 * name_scale + 6) - card_y;
	if (dirty_x < 0) dirty_x = 0;
	if (dirty_y < 0) dirty_y = 0;
	if (dirty_x + dirty_w > fb_width)  dirty_w = fb_width  - dirty_x;
	if (dirty_y + dirty_h > fb_height) dirty_h = fb_height - dirty_y;

	// Wallpaper (scaled+cached). Invalidate the per-page bake when core/res changes.
	Imlib_Image wp = cover_get_wallpaper();
	{
		const char *bcore = CoreName2;
		if (!bcore || !bcore[0]) bcore = "Menu";
		if (strcmp(bcore, g_baked_core) != 0 || g_baked_w != fb_width || g_baked_h != fb_height)
		{
			strncpy(g_baked_core, bcore, sizeof(g_baked_core) - 1);
			g_baked_core[sizeof(g_baked_core) - 1] = 0;
			g_baked_w = fb_width;
			g_baked_h = fb_height;
			g_page_baked[1] = g_page_baked[2] = false;
		}
	}

	// Background. First time this page is used for this core, lay down the whole
	// screen once. Afterwards, only repaint the card dirty-rect (fast) — this is
	// what makes scrolling responsive.
	imlib_context_set_image(target_img);
	imlib_image_set_has_alpha(1);
	imlib_context_set_blend(0);
	if (!g_page_baked[target_page])
	{
		if (wp) imlib_blend_image_onto_image(wp, 0, 0, 0, fb_width, fb_height, 0, 0, fb_width, fb_height);
		else { imlib_context_set_color(0, 0, 0, 255); imlib_image_fill_rectangle(0, 0, fb_width, fb_height); }
		g_page_baked[target_page] = true;
	}
	else
	{
		if (wp) imlib_blend_image_onto_image(wp, 0, dirty_x, dirty_y, dirty_w, dirty_h, dirty_x, dirty_y, dirty_w, dirty_h);
		else { imlib_context_set_color(0, 0, 0, 255); imlib_image_fill_rectangle(dirty_x, dirty_y, dirty_w, dirty_h); }
	}
	imlib_context_set_blend(1);

	bool show_placeholder = false;
	bool is_system = is_bios_or_system(game_name);

	if (!is_system && game_name && game_name[0] && (!cover_path || !cover_path[0]))
	{
		show_placeholder = true;
	}

	// Bottom edge of the actual drawn content (cover image / placeholder box). The
	// game name is placed right below THIS, not below the (possibly tall) card box —
	// otherwise on CRT the name drops to the bottom of the screen.
	int content_bottom = dest_y + dest_h;

	if (cover)
	{
		imlib_context_set_image(cover);
		int src_w = imlib_image_get_width();
		int src_h = imlib_image_get_height();

		// On low-res CRT the framebuffer pixels are non-square (240p shown as 4:3 =
		// tall pixels). Pre-stretch the effective source width so the cover DISPLAYS
		// at its natural aspect instead of looking vertically stretched. On HDMI
		// (fb_height >= 400) pixels are square, so eff_src_w == src_w (no change).
		int eff_src_w = src_w;
		if (fb_height < 400) eff_src_w = (src_w * 3 * fb_width) / (4 * fb_height);
		if (eff_src_w < 1) eff_src_w = 1;

		int img_w = dest_w;
		int img_h = (src_h * img_w) / eff_src_w;
		if (img_h > dest_h) { img_h = dest_h; img_w = (eff_src_w * img_h) / src_h; }

		int img_x = dest_x + (dest_w - img_w) / 2;   // centered
		int img_y = dest_y + (dest_h - img_h) / 2;
		content_bottom = img_y + img_h;             // name goes right under the image

		// Backing behind the cover image (black instead of grey).
		imlib_context_set_image(target_img);
		imlib_context_set_color(0, 0, 0, 255);
		imlib_image_fill_rectangle(dest_x, dest_y, dest_w, dest_h);

		// Area-average (box) downscale to the exact display size, then a 1:1 blit.
		// This is what kills the "borrada/serrilhada" look on the CRT: averaging all
		// covered source pixels gives a crisp, clean reduction instead of imlib's
		// blurry/aliased bilinear. For the non-shrink case (small source on a big
		// HDMI card) cover_box_downscale returns 0 and we smooth-scale as before.
		Imlib_Image scaled = cover_box_downscale(cover, src_w, src_h, img_w, img_h);

		imlib_context_set_image(target_img);
		imlib_context_set_blend(1);
		if (scaled)
		{
			imlib_context_set_anti_alias(0); // already at exact size — no resampling on blit
			imlib_blend_image_onto_image(scaled, 1, 0, 0, img_w, img_h, img_x, img_y, img_w, img_h);
			imlib_context_set_image(scaled);
			imlib_free_image();
		}
		else
		{
			// Upscale / 1:1: imlib's smooth scaler is fine here.
			imlib_context_set_anti_alias(1);
			imlib_blend_image_onto_image(cover, 1, 0, 0, src_w, src_h, img_x, img_y, img_w, img_h);
		}

		imlib_context_set_image(cover);
		imlib_free_image();

		imlib_context_set_image(target_img);
		imlib_context_set_color(0, 0, 0, 220);
		imlib_image_draw_rectangle(dest_x - 1, dest_y - 1, dest_w + 2, dest_h + 2);
	}
	else if (show_placeholder)
	{
		imlib_context_set_image(target_img);
		imlib_context_set_color(0, 0, 0, 255);
		imlib_image_fill_rectangle(dest_x, dest_y, dest_w, dest_h);

		imlib_context_set_color(0, 0, 0, 220);
		imlib_image_draw_rectangle(dest_x - 1, dest_y - 1, dest_w + 2, dest_h + 2);

		int no_cover_x = dest_x + (dest_w - 12 * 8) / 2;
		int no_cover_y = dest_y + (dest_h - 8) / 2;
		imlib_context_set_color(150, 150, 150, 255);
		draw_string(no_cover_x, no_cover_y, "NO COVER ART", 1);
	}

	// Draw the game name under the cover — but ONLY on HDMI (the card layout). On the
	// CRT we render full-screen, where a separate name is both redundant (the OSD list
	// already highlights the filename, and the box art carries the title) and would
	// land awkwardly at the bottom edge over the artwork.
	if (fb_height >= 400 && !is_system && game_name && game_name[0])
	{
		imlib_context_set_image(target_img);
		imlib_context_set_color(240, 240, 240, 255);

		int scale = (fb_width > 1280) ? 2 : 1;
		int max_chars = card_w / (8 * scale);
		std::string display_name = game_name;
		if ((int)display_name.length() > max_chars)
		{
			display_name = display_name.substr(0, max_chars - 3) + "...";
		}

		int text_w = display_name.length() * 8 * scale;
		int text_x = card_x + (card_w - text_w) / 2;
		int text_y = content_bottom + 8;            // just below the cover image
		// keep it on-screen
		if (text_y + 8 * scale > fb_height) text_y = fb_height - 8 * scale - 1;

		draw_string(text_x, text_y, display_name.c_str(), scale);
	}

	cover_request_flip(target_page);
}

// --- Background worker (ALL the slow work runs here, never on the input thread) ---
// The main thread only hands over the cover FOLDER + clean ROM name. The worker
// resolves the file (folder listing + existence check), loads, scales and renders.
// That keeps the OSD names/cursor perfectly fluid no matter how big the folder is.
static std::mutex g_queue_mutex;
static std::condition_variable g_queue_cv;
static std::string g_pending_folder = "";
static std::string g_pending_rom = "";
static bool g_pending_changed = false;
static bool g_worker_initialized = false;
static std::thread g_worker_thread;

static std::string cover_resolve(const std::string &folder, const std::string &rom); // defined below

static void cover_worker_loop()
{
	while (true)
	{
		std::string folder_to_load = "";
		std::string rom_to_load = "";

		{
			std::unique_lock<std::mutex> lock(g_queue_mutex);
			// 1. Wait until a pending draw event arrives
			g_queue_cv.wait(lock, [] { return g_pending_changed; });

			// 2. Debounce: reset a 150ms timer every time the user scrolls
			while (true)
			{
				g_pending_changed = false;
				if (g_queue_cv.wait_until(lock, std::chrono::system_clock::now() + std::chrono::milliseconds(150), [] { return g_pending_changed; }))
				{
					// Scroll changed again within 150ms, keep waiting
					continue;
				}
				else
				{
					// Scrolling paused for 150ms, proceed with loading
					break;
				}
			}

			folder_to_load = g_pending_folder;
			rom_to_load = g_pending_rom;
			g_pending_changed = false;
		}

		// Resolve the actual cover file HERE (off the input thread) and render.
		std::string path = cover_resolve(folder_to_load, rom_to_load);

		{
			std::lock_guard<std::mutex> lock(g_render_mutex);
			cover_draw_internal(path.empty() ? "" : path.c_str(),
				rom_to_load.empty() ? NULL : rom_to_load.c_str());
		}
	}
}

// Hand the highlighted entry to the worker. Cheap: no disk I/O on the input thread.
static void cover_queue(const char *folder, const char *rom)
{
	if (is_menu() && !g_ext_arcade) return; // runs in the menu only for an active arcade cover

	std::string f = folder ? folder : "";
	std::string r = rom ? rom : "";

	{
		std::lock_guard<std::mutex> lock(g_queue_mutex);
		g_pending_folder = f;
		g_pending_rom = r;
		g_pending_changed = true;
	}
	g_queue_cv.notify_one();

	if (!g_worker_initialized)
	{
		g_worker_initialized = true;
		g_worker_thread = std::thread(cover_worker_loop);
		g_worker_thread.detach();
	}
}

// Does <fname> exist in /media/fat/covers/<folder>/ ? Backed by an in-memory listing
// of the folder (read once via readdir), so each check is an O(1) set lookup instead
// of a per-selection stat() on the SD card. A stat() in a huge folder (e.g. a full
// /covers/Mame/ pack) is a linear directory scan on exFAT/FAT — slow, and run on the
// input thread, which is exactly what made arcade covers lag/appear late.
static std::string           g_covdir_path  = "\x01"; // sentinel != any real path
static std::set<std::string> g_covdir_files;

static bool cover_file_in_dir(const char *folder, const char *fname)
{
	char dir[1024];
	snprintf(dir, sizeof(dir), "/media/fat/covers/%s", folder);

	if (g_covdir_path != dir)
	{
		g_covdir_path = dir;
		g_covdir_files.clear();
		DIR *d = opendir(dir);
		if (d)
		{
			struct dirent *e;
			while ((e = readdir(d)))
			{
				std::string n = e->d_name;
				for (auto &c : n) c = (char)tolower((unsigned char)c);
				g_covdir_files.insert(n);
			}
			closedir(d);
		}
	}

	std::string key = fname;
	for (auto &c : key) c = (char)tolower((unsigned char)c);
	return g_covdir_files.find(key) != g_covdir_files.end();
}

// Resolve the cover file for (folder, rom) — runs on the WORKER, so the folder
// listing / existence check never blocks the input thread. "" = no cover found.
static std::string cover_resolve(const std::string &folder, const std::string &rom)
{
	if (folder.empty() || rom.empty()) return "";

	std::string png = rom + ".png";
	std::string jpg = rom + ".jpg";
	if (cover_file_in_dir(folder.c_str(), png.c_str())) return "/media/fat/covers/" + folder + "/" + png;
	if (cover_file_in_dir(folder.c_str(), jpg.c_str())) return "/media/fat/covers/" + folder + "/" + jpg;
	return "";
}

// --- Public entry point used by the menu file browser -----------------------
// Runs on the INPUT thread, so it does the bare minimum: dedup on the entry name and
// hand the folder + clean name to the worker. NO disk I/O here → OSD/cursor stay fluid.
void cover_on_select(const char *filename, int is_dir)
{
	if (fe_active()) return; // the frontend shows the artwork itself

	const char *fn = (filename && filename[0]) ? filename : "";
	const bool  menu = is_menu();

	bool is_mra = false;
	if (fn[0] && !is_dir) { const char *e = strrchr(fn, '.'); is_mra = (e && !strcasecmp(e, ".mra")); }

	if (menu)
	{
		// External (main) menu: only arcades (.mra) get a cover, drawn by the SAME
		// machinery the cores use. Anything else → leave the menu wallpaper alone.
		if (!is_mra)
		{
			if (g_ext_arcade) cover_hide(); // clears g_ext_arcade and restores the wallpaper
			return;
		}
		g_ext_arcade = true;
		// No game-screen snapshot in the menu (it would flash white). Plain black
		// background — on the CRT the full-screen card fills the whole screen anyway.
	}
	else if (cover_active_page.load(std::memory_order_acquire) == 0 && !g_wp_snapshot)
	{
		g_wp_snapshot = capture_game_screen_as_wallpaper();
	}

	// Dedup on the raw entry name only (cheap). cover_need_render forces a re-queue
	// after a hide/reset even if the cursor is still on the same entry.
	if (!cover_need_render && strcmp(fn, last_checked_item) == 0) return;
	cover_need_render = false;
	strncpy(last_checked_item, fn, sizeof(last_checked_item) - 1);
	last_checked_item[sizeof(last_checked_item) - 1] = 0;

	char folder[256] = "", rom[256] = "";
	if (fn[0] && !is_dir)
	{
		strncpy(rom, fn, sizeof(rom) - 1);
		rom[sizeof(rom) - 1] = 0;
		char *dot = strrchr(rom, '.');
		if (dot) *dot = 0;

		const char *cf = CoreName2;
		if (!cf || !cf[0]) cf = "Menu";
		if (is_mra) cf = "Mame"; // arcade box art lives in the shared Mame folder
		strncpy(folder, cf, sizeof(folder) - 1);
		folder[sizeof(folder) - 1] = 0;
	}

	cover_queue(folder, rom);
}
