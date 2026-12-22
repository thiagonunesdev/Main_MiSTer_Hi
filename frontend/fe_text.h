// The language of the frontend. English is the key: texts without a translation stay as they are.
#ifndef FE_TEXT_H
#define FE_TEXT_H

#include <string>

enum { FE_ENGLISH, FE_PORTUGUESE, FE_LANGUAGES };

void fe_language_set(int language); // main thread; the others only read
int  fe_language();
const char *fe_language_name(int language); // "English"

const char *tr(const char *english);
std::string tr_list(const std::string &english, const char *between = ", "); // each part of "USA, Europe"

#endif
