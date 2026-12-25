// Frontend for the MiSTer menus on the HPS framebuffer.
//
// It takes over the main menu and, during a game, the lists of games and the video filters, over a photo
// of the game. All other menus of a game stay on the stock OSD, the only layer the FPGA can show over a
// live picture; its colour is changed when the core is loaded (fe_tint.cpp).
// menu.cpp keeps doing the actual work. Upstream files
// only carry small calls marked "FRONTEND HOOK":
//   osd.cpp    write/clear/enable/disable/update
//   menu.cpp   PrintDirectory(), MENU_FILE_SELECT2, SelectFile(), changeDir()
//   video.cpp  video_menu_bg(), video_fb_enable(), video_preview()
#ifndef FRONTEND_H
#define FRONTEND_H

#define FE_VERSION "1.0-beta8.4.1" // shown in the settings; a new one for each release

// Nonzero when the frontend draws the menus. Zero means the stock OSD is in use:
// core without framebuffer support, rotated OSD, or /media/fat/frontend/disabled exists.
int  fe_active();

void fe_osd_line(int n, const char *s);
void fe_osd_title(const char *s);
void fe_osd_clear();
int  fe_osd_enable(int mode); // nonzero: handled
int  fe_osd_hold();     // nonzero: keep what the stock OSD shows until our screen replaces it
void fe_osd_disable();
void fe_osd_text(const unsigned char *text); // what the OSD shows, 256 bytes per line
void fe_poll();
void fe_settings_flush(); // before the program ends: what is not yet in the MiSTer.ini         // from OsdUpdate(), main thread
int  fe_lens_key(unsigned int key); // any key, before the menus see it. Nonzero: it was for the photo of a running game

void fe_dirlist(int options, const char *ext, int row); // SCANO_ flags, extensions, menu row that opened the browser

// The game browser follows the folder: inside the folder of another system it lists the games of
// that system, and choosing one starts its core with it.
void fe_browse_start(char *path, const char *ext, int *options); // from SelectFile(); no extensions: not a list of games
void fe_browse(char *path, char *ext, unsigned int *options); // the folder has changed
int  fe_single(unsigned int flags);  // nonzero: open this folder or zip at once if it holds a single game
int  fe_launch(const char *path);    // nonzero: another core is being loaded

// Nonzero: this entry of the menu of a core ("FS1,NESFDS,Load;", "S0,CUECHD;") takes this file.
// For games started by an .mgl file whose slot the core does not have
int  fe_slot(const char *entry, const char *path);

// What was started last, newest first. Nonzero: there is an entry n
int  fe_recent(int n, const char **path, const char **label);
void fe_recent_core(const char *path, const char *label); // chosen in the list of cores
void fe_recent_clear();
// Nonzero: this is a game of a console, and its core is being loaded, or it was said why not
int  fe_recent_open(const char *path);
void video_console_home();            // the cursor of the terminal, away from the page of the frontend

void fe_played(const char *path);     // a file was loaded into a core: from recent_update(), or by an .mgl file
void fe_send_results();                // a match is over: the Community hands it in, on its own

// Keys of the file browser, for what the stock menu does not have: entries around the folders of
// the main menu, consoles, search, favorites. Zero: not handled.
// 1 open Recent, 2 Scripts, 3 Settings, 4 nothing left to do, 5 go to the last folder, 6 to the
// first, 7 open fe_folder(), 8 show the list again, 9 leave the folder, 10 start the core itself:
// leave the games of a console, then choose the entry under the cursor. From 11 on, of the settings:
// 11 buttons of the joypad, 12 of the mouse, 13 keyboard, 14 forget the buttons, 16 documents,
// 17 leave the documents or the scripts, 18 the list of cores, for another tab, 19 read fe_manual_file()
const char *fe_folder();
int  fe_home(unsigned int key, bool up, bool down, bool select);
// A menu of the system is about to open in the main menu. Nonzero: ours take its place, show the list of cores
int  fe_settings();

// From ScanDirectory(): the line this list has below "..", or null
#define FE_NO_GAME ":no game"
const char *fe_extra_line(const char *path);

// Left and right held in a list of games jump from letter to letter. hold: how often this press
// has repeated, 1 the first time. 0 not handled, 1 the cursor has moved, 2 nothing to do
int  fe_letter(unsigned int key, int hold);
const char *fe_slow_pdf(int line);         // why this PDF takes long, two lines for the terminal
void fe_forget_place();                   // the MiSTer starts again: the main menu opens at the systems
extern int fe_pdf;                       // the PDF viewer is open: Start and Select zoom
int  fe_turn(unsigned int key);          // L and R with the tabs in sight, outside of their lists. Nonzero: open the list of cores
const char *fe_updater();                // the script that installs a newer version
const char *fe_manual_file();            // the manual that was chosen, relative to the root
int  fe_find_manual(const char *rom, char *path, int size); // of a game that was loaded. Nonzero: found
int  fe_stays();                        // settings, search, lists: not hidden after osd_timeout, like the settings of the menu
int  fe_menu_button(uint32_t *key, unsigned char *menu, bool list); // main menu. Below zero: hide it, above: show it again
int  fe_once(unsigned int key);           // nonzero: this key does not repeat while it is held

void *fe_core_colour(const char *path, const void *core, size_t *size); // from fpga_load_rbf(). Zero: load it as it is, or else a copy to free
int  fe_menu_bg(int n, int idle);         // nonzero: handled, skip the stock wallpaper
void fe_switch(unsigned flags);           // sends the framebuffer flags in the gap between two frames
void fe_page_lost();                      // somebody else has drawn over it; any thread
int  fe_fb_565(int page);                 // the overlay page is RGB565
int  fe_fb_request(int enable, int page); // nonzero: handled, leave the framebuffer alone

#endif
