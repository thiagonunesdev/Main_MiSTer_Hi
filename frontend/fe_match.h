// A match that counts: a game of an arcade started from the Community, the same for everybody. From the start of the
// game to its end there is no menu, no pause, no saved state, no other setting and one coin. The saved settings and
// the table of records of the person are neither read nor written.
#ifndef FE_MATCH_H
#define FE_MATCH_H
#include <stdint.h>

#define FE_MATCH_ORDER  "/tmp/hi_match"        // what is played, written right before the core is loaded; it counts once
#define FE_MATCH_RESULT "/media/fat/frontend/community/result." // and the round: one file for each match, until the server has it

enum { MATCH_NO, MATCH_LOADING, MATCH_READY, MATCH_LIVE, MATCH_OVER, MATCH_EMPTY, MATCH_BROKEN } ; // EMPTY: over, without a score

void fe_match_open(const char *mra);    // the game is about to be sent to the core
void fe_match_loaded(const char *sum);  // it was sent, and what it was
int  fe_match();                        // one of the above
bool fe_match_table(uint8_t *to, int size); // the table everybody starts with instead of the own one
void fe_match_start();                  // the game is loaded anew, and then it counts
void fe_match_leave();                  // back to the menu
bool fe_match_info(const char *text = nullptr, int ms = 0); // Info() while the notice stands: true, it is shown afterwards. Without a text: now is the time
void fe_match_poll();                   // main thread, each turn
bool fe_match_key(int key, int press);  // true: this key goes nowhere
uint32_t fe_match_buttons(uint32_t map); // what the core gets of the buttons of a controller
int  fe_match_line(int n, char *s, int size); // the lines of the box; nonzero: this entry can be chosen
int  fe_match_choice(int entry);        // 1 start, 2 the buttons, 3 leave

#endif
