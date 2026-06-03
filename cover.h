#ifndef COVER_H
#define COVER_H

// =============================================================================
// Box-art cover overlay (custom feature, NOT part of upstream MiSTer).
//
// All of the implementation lives in cover.cpp. To keep this easy to re-apply
// on top of new MiSTer releases, the only touch points in upstream files are
// the small hook calls declared below (search for "COVER HOOK"):
//
//   menu.cpp     PrintDirectory()          -> cover_on_select()
//   menu.cpp     ScrollLongName()          -> cover_flip()
//   user_io.cpp  user_io_osd_key_enable()  -> cover_hide()
//   video.cpp    video_menu_bg()           -> cover_reset()
//
// cover.cpp also relies on a few framebuffer accessors exported from video.h
// (video_get_fb_base/width/height/size) and on video_fb_enable().
// =============================================================================

// Highlighted file-list entry changed. filename is the raw entry name (NULL if
// the list is empty); is_dir is nonzero for folders / "..". Resolves the cover
// path under /media/fat/covers/<core>/ and queues an async render.
void cover_on_select(const char *filename, int is_dir);

// Run from the menu main loop: performs the vsync-synced framebuffer page flip
// for whatever the background render thread has prepared.
void cover_flip();

// Run when the OSD closes (e.g. a game is launched): disables the cover
// framebuffer so the core's own video becomes visible again.
void cover_hide();

// Drop cover page/flip state. Called when entering the main MENU core or on a
// core/video-mode change, so the next core OSD re-initializes cleanly.
void cover_reset();

#endif
