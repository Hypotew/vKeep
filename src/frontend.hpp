#pragma once

#include <array>
#include <cstddef>
#include <string>
#include <thread>
#include <vector>

#include "attempts.hpp"
#include "screen.hpp"
#include "tty.hpp"

// The lock screen and its input. Stays active until destroyed.
class Frontend {
public:
    Frontend(Tty& tty, const std::string& user, bool all_consoles, AttemptLog& attempts);
    ~Frontend();
    Frontend(const Frontend&) = delete;
    Frontend& operator=(const Frontend&) = delete;

    // Returns a malloc-allocated response, as PAM expects, or nullptr if
    // the terminal is gone.
    char* ask(const char* prompt, bool echo);
    void notice(const char* message, bool is_error);

    void begin_attempt();
    void report_wrong_password();
    void report_error(const std::string& message);
    void report_success(); // leaves time to see the confirmation
    void pause(int milliseconds); // keeps the screen up to date and discards typed input

    bool prompted() const { return prompted_; }
    bool hung_up() const;

private:
    enum class Parser { Normal, Escape, Csi, ConsoleFunctionKey, Ss3 };

    void draw();
    void watch_attempts();
    void start_spinner();
    void stop_spinner();
    void clear_secret();
    bool feed(char byte); // returns true once the input is submitted
    void sync_field();

    Tty& tty_;
    AttemptLog& attempts_;
    ScreenState state_;
    std::vector<std::string> last_rows_;
    TtySize last_size_{};
    int last_minute_ = -1;
    std::jthread spinner_; // only writes while the main thread is blocked in PAM
    Parser parser_ = Parser::Normal;
    bool prompted_ = false;
    int failures_ = 0;

    static constexpr std::size_t SECRET_CAPACITY = 512;
    std::array<char, SECRET_CAPACITY> secret_{};
    std::size_t secret_length_ = 0;
};
