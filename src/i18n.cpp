#include "i18n.hpp"

#include <cstdlib>
#include <string_view>

namespace {

bool detect_french() {
    for (const char* name : {"LC_ALL", "LC_MESSAGES", "LANG"}) {
        const char* value = std::getenv(name);
        if (value == nullptr || value[0] == '\0')
            continue;
        const std::string_view locale = value;
        return locale.starts_with("fr") &&
               (locale.size() == 2 || std::string_view("_.@").find(locale[2]) != std::string_view::npos);
    }
    return false;
}

} // namespace

bool french() {
    static const bool chosen = detect_french();
    return chosen;
}

std::string tr(const char* english, const char* french_text) {
    return french() ? french_text : english;
}
