#pragma once

#include <chrono>
#include <optional>
#include <string>
#include <vector>

#include <sys/types.h>

#include "notify.hpp"

enum class Attempt { WrongPassword, ConsoleSwitch };

// Directory for photos and logs: $XDG_STATE_HOME/vkeep, or ~/.local/state/vkeep.
std::string state_directory(const std::string& home);

// Keeps track of attempts and, if photos are requested, takes one of each.
// Each attempt is also sent as an alert, with its photo once taken.
// Nothing here may get in the way of the lock: any error simply leaves fewer traces.
class AttemptLog {
public:
    AttemptLog(const std::string& home, bool photos_wanted, std::string camera, Notifier& notifier);
    ~AttemptLog();
    AttemptLog(const AttemptLog&) = delete;
    AttemptLog& operator=(const AttemptLog&) = delete;

    void record(Attempt attempt);
    void poll(); // reaps a finished capture, kills one that is stuck
    void finish(); // gives a running capture a short time to complete
    std::string summary() const; // text to display after unlocking
    std::size_t count() const { return entries_.size(); }

private:
    using Clock = std::chrono::steady_clock;

    struct Entry {
        Attempt attempt;
        std::string time;
        std::string photo;
    };

    std::string start_photo(const std::string& stamp, std::string& problem);
    void stop_capture();
    void capture_done(bool succeeded); // sends the alert that was waiting for the photo

    std::string directory_;
    bool photos_wanted_;
    std::string camera_; // empty if no camera was found
    Notifier& notifier_;
    std::optional<Alert> pending_alert_; // alert for the capture in progress
    std::vector<Entry> entries_;
    pid_t capture_ = -1;
    Clock::time_point capture_started_{};
    std::optional<Clock::time_point> last_photo_;
    std::optional<Clock::time_point> last_switch_;
    int photos_ = 0;
};
