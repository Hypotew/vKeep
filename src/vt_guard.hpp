#pragma once

#include <linux/vt.h>

// True if someone has tried to switch consoles since the last call.
bool consume_console_switch_attempt();

// Prevents leaving the virtual console for as long as the object exists.
// The kernel returns the console to automatic mode if the process dies.
class VtGuard {
public:
    explicit VtGuard(int tty_fd);
    ~VtGuard();
    VtGuard(const VtGuard&) = delete;
    VtGuard& operator=(const VtGuard&) = delete;

private:
    int fd_;
    vt_mode saved_{};
};
