// The language of the stock pages and of the menus of the cores, which reach the OSD as finished lines.
// Only what is drawn changes: no option, file or saved value. One dictionary of words for every core, none has
// entries of its own, and what is not in it stays in English. A line never becomes longer than there is room for:
// a shorter word is taken, or the English one.
#ifndef FE_OSD_TR_H
#define FE_OSD_TR_H

#include <string>

// Everything returned is Latin-1, letters from 0xC0 on are drawn with fe_glyph()
bool fe_osd_line_tr(const char *line, std::string &out);           // a line of a page, its columns stay in place
bool fe_osd_text_tr(const char *text, std::string &out, int width); // lines of free length up to width: messages, titles

const char *fe_osd_help(const char *text); // the sentences that scroll through the last line

// The eight columns of a letter with its accent, for rows of eight. font: the one in use
const unsigned char *fe_glyph(const unsigned char (*font)[8], unsigned char c);

#endif
