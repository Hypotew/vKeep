#pragma once

#include <string>
#include <utility>
#include <vector>

#include <sys/types.h>

// The contents of ~/.config/vkeep/config, and any problems found in it.
struct NotifyConfig {
    std::string path;
    std::string webhook; // empty: alerts disabled
    std::vector<std::string> warnings;
};

NotifyConfig load_notify_config(const std::string& home);

// Embed colors, taken from the logo.
namespace alert_color {
constexpr int BLUE = 0x2f6fd1;   // locked
constexpr int VIOLET = 0x8a63e6; // test
constexpr int CORAL = 0xe5534b;  // attempt
constexpr int GREEN = 0x3fb950;  // unlocked
constexpr int AMBER = 0xd29922;  // lock interrupted, alerts suspended
} // namespace alert_color

// A Discord message: one line for the phone notification, then an embed.
struct Alert {
    std::string headline;
    std::string title;
    std::string description;
    int color = alert_color::BLUE;
    std::vector<std::pair<std::string, std::string>> fields; // displayed side by side
    std::string photo;                                       // displayed large in the embed
};

// Sends alerts to a Discord channel through its webhook. curl runs in its own process:
// the lock never waits for the network, and a failed send only leaves a line in the error log.
class Notifier {
public:
    Notifier(std::string webhook, std::string error_log);
    Notifier(const Notifier&) = delete;
    Notifier& operator=(const Notifier&) = delete;

    bool enabled() const { return !webhook_.empty(); }
    const std::string& host() const { return host_; }

    // essential: sent even when the alert limit has been reached (lock, unlock).
    void send(const Alert& alert, bool essential = false);
    void poll(); // reaps finished sends

    // For --test-notify: sends, waits for completion and lets curl write its errors to the terminal.
    // Returns curl's exit code, or -1 if it could not be started.
    int send_and_wait(const Alert& alert);

private:
    pid_t spawn(const Alert& alert, bool to_terminal);
    void log_error(const std::string& message) const;

    std::string webhook_;
    std::string error_log_;
    std::string host_;
    std::vector<pid_t> running_;
    int sent_ = 0;
    bool suspended_ = false;
};
