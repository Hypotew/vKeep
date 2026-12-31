#pragma once

#include <cstddef>
#include <ctime>
#include <string>
#include <vector>

#include "tty.hpp"

enum class StatusKind { None, Info, Error, Success };

struct ScreenState {
    std::string user;
    std::string tty;
    bool all_consoles = false;
    bool console = false;   // Linux console: 16 colors, limited font
    bool truecolor = false; // ignored on the console
    std::tm locked_at{};

    std::string prompt;
    bool checking = false;
    unsigned spinner_frame = 0;
    std::size_t hidden_cells = 0; // number of dots displayed for hidden input
    bool echo = false;
    std::string echoed; // visible input, only if PAM asks for it to be echoed

    StatusKind status_kind = StatusKind::None;
    std::string status;
};

// Builds the screen rows, already positioned, without ever receiving the password.
std::vector<std::string> render_rows(const ScreenState& state, TtySize size, const std::tm& now);

// Sequence that loads the lock's colors into the Linux console palette.
std::string console_palette();
