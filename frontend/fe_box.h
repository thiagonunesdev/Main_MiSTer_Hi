// What the main menu did in the last minutes, for finding faults: each key, each picture with the time it took,
// each change of the video output. Only numbers, in a file of fixed size in the memory of the machine (/tmp):
// nothing goes to the card, and during a game it does not exist. Only for versions that are being tried out,
// built with -DFE_BOX; in all others these calls are empty
#ifndef FE_BOX_H
#define FE_BOX_H

enum
{
	BOX_START = 'P',  // the menu has started
	BOX_KEY = 'K',    // a: key, as the input hands it over
	BOX_TAKEN = 'M',  // a: key, as the menu takes it
	BOX_JOB = 'J',    // a: tab, b: entry, c: how many, d: which menu: something new is to be drawn
	BOX_DRAWN = 'D',  // a: 1 held, 2 ready, 4 cut short, 8 all of it, b: us it took, c: where the light piece of the tabs is, in hundredths, d: areas
	BOX_SHOWN = 'S',  // what was held is on the page. b: us
	BOX_STALL = 'L',  // the main loop, which reads the buttons, was away. b: us
	BOX_MODE = 'V',   // a: 1 when direct, b: width, c: height, d: kHz
	BOX_FRAME = 'F',  // a: on and which page, b: width, c: height, d: address
	BOX_AGAIN = 'R',  // all is drawn anew
	BOX_GUEST = 'G',  // a: what the other tab was told, or 'x': it was ended
};

#ifdef FE_BOX
struct FeBoxFile;
extern FeBoxFile *fe_box_file;       // zero: off
void fe_box_open(bool menu);         // before the first entry
void fe_box_write(int kind, int a, int b, int c, int d);
void fe_box_beat();                  // once in each turn of the main loop
long long fe_box_us();
inline void fe_box(int kind, int a = 0, int b = 0, int c = 0, int d = 0) { if (fe_box_file) fe_box_write(kind, a, b, c, d); } // any thread
#else
inline void fe_box_open(bool) {}
inline void fe_box_beat() {}
inline long long fe_box_us() { return 0; }
inline void fe_box(int, int = 0, int = 0, int = 0, int = 0) {}
#endif

#endif
