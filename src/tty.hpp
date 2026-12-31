#pragma once

#include <cstddef>
#include <string>

#include <termios.h>

struct TtySize {
    int rows;
    int cols;
};

enum class TtyRead { Data, Timeout, Interrupted, Hangup };

// The process's controlling terminal, which must be in the foreground.
class Tty {
public:
    Tty();
    ~Tty();
    Tty(const Tty&) = delete;
    Tty& operator=(const Tty&) = delete;

    void enter_raw_mode();
    void flush_input();

    // Waits at most timeout_ms. `count` is only valid if the result is Data.
    TtyRead read_input(char* buffer, std::size_t capacity, int timeout_ms, std::size_t& count);
    bool write_all(const std::string& data);

    int fd() const { return fd_; }
    const std::string& path() const { return path_; }
    bool is_virtual_console() const;
    TtySize size() const;

private:
    int fd_ = -1;
    std::string path_;
    termios saved_{};
    bool raw_ = false;
};
