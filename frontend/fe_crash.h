// Nothing restarts MiSTer when it crashes: the screen stays frozen until power off. This starts
// it again with the same core and leaves the reason in FE_CRASH_LOG.
#ifndef FE_CRASH_H
#define FE_CRASH_H

#ifndef FE_CRASH_LOG
#define FE_CRASH_LOG "/media/fat/frontend/crash.txt"
#define FE_CRASH_OFF "/tmp/frontend_off" // two crashes within a minute: the stock OSD until power off
#define FE_CRASH_STAMP "/tmp/frontend_crash"
#endif

void fe_crash_init(); // from the main thread
void fe_crash_beat(); // the main loop is alive; it is recorded when it stops for long

#endif
