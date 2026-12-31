#pragma once

#include <string>

// True on a French system. Same rule as scripts/lib/i18n.sh: the first non-empty variable
// among LC_ALL, LC_MESSAGES and LANG wins, and any other language gets English.
bool french();

// Picks the text in the user's language.
std::string tr(const char* english, const char* french_text);
