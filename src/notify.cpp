#include "notify.hpp"

#include <array>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <exception>
#include <fstream>
#include <vector>

#include <limits.h>

#include <fcntl.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "i18n.hpp"

extern char** environ;

namespace {

constexpr int MAX_ALERTS_PER_LOCK = 30; // Discord rate-limits webhooks, and a persistent intruder must not flood the channel
constexpr std::size_t MAX_RUNNING = 8;
#ifndef VKEEP_VERSION
#define VKEEP_VERSION "dev"
#endif

std::string trim(const std::string& text) {
    const auto first = text.find_first_not_of(" \t\r");
    if (first == std::string::npos)
        return "";
    const auto last = text.find_last_not_of(" \t\r");
    return text.substr(first, last - first + 1);
}

std::string config_directory(const std::string& home) {
    const char* config = std::getenv("XDG_CONFIG_HOME");
    if (config != nullptr && config[0] == '/')
        return std::string(config) + "/vkeep";
    return home + "/.config/vkeep";
}

std::string json_string(const std::string& text) {
    std::string out = "\"";
    for (const unsigned char c : text) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += static_cast<char>(c);
        } else if (c == '\n') {
            out += "\\n";
        } else if (c < 0x20) {
            std::array<char, 8> code{};
            std::snprintf(code.data(), code.size(), "\\u%04x", c);
            out += code.data();
        } else {
            out += static_cast<char>(c);
        }
    }
    return out + '"';
}

// Quoted string for a curl config file, and for a file name in -F.
std::string quoted(const std::string& text) {
    std::string out = "\"";
    for (const char c : text) {
        if (c == '"' || c == '\\')
            out += '\\';
        out += c;
    }
    return out + '"';
}

std::string utc_timestamp() {
    const std::time_t timestamp = std::time(nullptr);
    std::tm now{};
    gmtime_r(&timestamp, &now);
    std::array<char, 32> buffer{};
    std::strftime(buffer.data(), buffer.size(), "%Y-%m-%dT%H:%M:%SZ", &now);
    return buffer.data();
}

// The message in Discord API format; the embed time is shown in the phone's time zone.
std::string payload_json(const Alert& alert) {
    std::string embed = "{\"title\":" + json_string(alert.title) + ",\"color\":" + std::to_string(alert.color);
    if (!alert.description.empty())
        embed += ",\"description\":" + json_string(alert.description);
    if (!alert.fields.empty()) {
        embed += ",\"fields\":[";
        for (std::size_t i = 0; i < alert.fields.size(); ++i) {
            embed += (i > 0 ? ",{\"name\":" : "{\"name\":") + json_string(alert.fields[i].first) +
                     ",\"value\":" + json_string(alert.fields[i].second) + ",\"inline\":true}";
        }
        embed += "]";
    }
    if (!alert.photo.empty()) {
        const std::string name = alert.photo.substr(alert.photo.find_last_of('/') + 1);
        embed += ",\"image\":{\"url\":" + json_string("attachment://" + name) + "}";
    }
    embed += ",\"footer\":{\"text\":" + json_string(std::string("vKeep ") + VKEEP_VERSION) + "}";
    embed += ",\"timestamp\":" + json_string(utc_timestamp()) + "}";
    return "{\"content\":" + json_string(alert.headline) + ",\"username\":\"vKeep\",\"embeds\":[" + embed +
           "],\"allowed_mentions\":{\"parse\":[]}}";
}

std::string local_host() {
    std::array<char, HOST_NAME_MAX + 1> name{};
    if (gethostname(name.data(), name.size() - 1) != 0 || name[0] == '\0')
        return tr("computer", "machine");
    return name.data();
}

} // namespace

NotifyConfig load_notify_config(const std::string& home) {
    NotifyConfig config;
    config.path = config_directory(home) + "/config";
    std::ifstream file(config.path);
    if (!file)
        return config; // no file means no alerts, which is the normal case

    struct stat info{};
    if (stat(config.path.c_str(), &info) == 0 && (info.st_mode & 077) != 0)
        config.warnings.push_back(config.path + tr(" is readable by other accounts, which could post to your channel: chmod 600 ",
                                                   " est lisible par d'autres comptes, qui pourraient écrire sur ton salon : chmod 600 ") + config.path);

    std::string line;
    int number = 0;
    while (std::getline(file, line)) {
        ++number;
        line = trim(line);
        if (line.empty() || line[0] == '#')
            continue;
        const auto equal = line.find('=');
        if (equal == std::string::npos) {
            config.warnings.push_back(config.path + tr(", line ", ", ligne ") + std::to_string(number) + tr(": missing \"=\"", " : il manque « = »"));
            continue;
        }
        const std::string key = trim(line.substr(0, equal));
        std::string value = trim(line.substr(equal + 1));
        if (value.size() >= 2 && value.front() == '"' && value.back() == '"')
            value = value.substr(1, value.size() - 2);
        if (key != "discord_webhook") {
            config.warnings.push_back(config.path + tr(", line ", ", ligne ") + std::to_string(number) + tr(": unknown setting \"", " : réglage inconnu « ") + key + tr("\"", " »"));
        } else if (value.rfind("https://", 0) != 0 || value.find_first_of(" \t") != std::string::npos) {
            config.warnings.push_back(config.path + tr(", line ", ", ligne ") + std::to_string(number) +
                                      tr(": discord_webhook must be an https:// address, alerts disabled",
                                         " : discord_webhook doit être une adresse https://, alertes désactivées"));
            config.webhook.clear();
        } else {
            config.webhook = value;
        }
    }
    return config;
}

Notifier::Notifier(std::string webhook, std::string error_log)
    : webhook_(std::move(webhook)), error_log_(std::move(error_log)), host_(local_host()) {}

void Notifier::send(const Alert& alert, bool essential) {
    if (!enabled())
        return;
    try {
        poll();
        if (!essential) {
            if (sent_ >= MAX_ALERTS_PER_LOCK) {
                if (!suspended_) {
                    suspended_ = true;
                    Alert pause;
                    pause.headline = tr("⏸️ Alerts suspended on **", "⏸️ Alertes suspendues sur **") + host_ + "**";
                    pause.title = tr("⏸️ Alerts suspended", "⏸️ Alertes suspendues");
                    pause.description = tr("Too many attempts: no more alerts until unlocking, which will be reported with a summary.",
                                           "Trop de tentatives : plus d'alerte jusqu'au déverrouillage, qui sera signalé avec le bilan.");
                    pause.color = alert_color::AMBER;
                    pause.fields = {{"Machine", host_}};
                    const pid_t pid = spawn(pause, false);
                    if (pid > 0)
                        running_.push_back(pid);
                }
                return;
            }
            if (running_.size() >= MAX_RUNNING) {
                log_error(tr("alert dropped: too many sends in progress", "alerte abandonnée : trop d'envois en cours"));
                return;
            }
            ++sent_;
        }
        if (const pid_t pid = spawn(alert, false); pid > 0)
            running_.push_back(pid);
    } catch (const std::exception&) {
        // A lost alert is better than a lock that stops.
    }
}

void Notifier::poll() {
    std::erase_if(running_, [this](pid_t pid) {
        int status = 0;
        // Never waitpid(-1): PAM and the camera wait for their own processes.
        if (waitpid(pid, &status, WNOHANG) != pid)
            return false;
        if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
            log_error(tr("send failed (curl: code ", "échec de l'envoi (curl : code ") + std::to_string(WIFEXITED(status) ? WEXITSTATUS(status) : -1) + ")");
        return true;
    });
}

int Notifier::send_and_wait(const Alert& alert) {
    const pid_t pid = spawn(alert, true);
    if (pid <= 0)
        return -1;
    int status = 0;
    while (waitpid(pid, &status, 0) == -1 && errno == EINTR) {
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

pid_t Notifier::spawn(const Alert& alert, bool to_terminal) {
    // The webhook URL is a secret: it goes through a pipe, never on the command line,
    // which anyone can read with ps.
    std::string config = "silent\nshow-error\nfail\nmax-time = 20\nretry = 3\nretry-max-time = 90\noutput = /dev/null\n";
    config += "url = " + quoted(webhook_) + "\n";
    config += "form-string = " + quoted("payload_json=" + payload_json(alert)) + "\n";
    if (!alert.photo.empty())
        config += "form = " + quoted("files[0]=@" + quoted(alert.photo) + ";type=image/jpeg") + "\n";

    int pipe_fds[2];
    if (pipe2(pipe_fds, O_CLOEXEC) != 0)
        return -1;

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, pipe_fds[0], STDIN_FILENO);
    posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
    if (!to_terminal)
        posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, error_log_.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0600);

    // Separate session: curl finishes sending even after the lock exits or the terminal closes.
    sigset_t defaults;
    sigemptyset(&defaults);
    for (const int signum : {SIGINT, SIGQUIT, SIGTERM, SIGTSTP, SIGTTIN, SIGTTOU, SIGPIPE, SIGHUP})
        sigaddset(&defaults, signum);
    posix_spawnattr_t attributes;
    posix_spawnattr_init(&attributes);
    posix_spawnattr_setsigdefault(&attributes, &defaults);
    posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETSIGDEF | (to_terminal ? 0 : POSIX_SPAWN_SETSID));

    // -q first: a ~/.curlrc must not alter the request.
    const char* const arguments[] = {"curl", "-q", "--config", "-", nullptr};
    pid_t pid = -1;
    const int status = posix_spawnp(&pid, "curl", &actions, &attributes, const_cast<char* const*>(arguments), environ);
    posix_spawn_file_actions_destroy(&actions);
    posix_spawnattr_destroy(&attributes);
    close(pipe_fds[0]);
    if (status != 0) {
        close(pipe_fds[1]);
        log_error(tr("curl could not be started: ", "curl n'a pas pu être lancé : ") + std::strerror(status));
        return -1;
    }

    // A few hundred bytes: the pipe takes them all at once, even if curl is slow to read.
    const char* data = config.data();
    std::size_t left = config.size();
    while (left > 0) {
        const ssize_t written = write(pipe_fds[1], data, left);
        if (written < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
        data += written;
        left -= static_cast<std::size_t>(written);
    }
    close(pipe_fds[1]);
    return pid;
}

void Notifier::log_error(const std::string& message) const {
    const std::time_t timestamp = std::time(nullptr);
    std::tm now{};
    localtime_r(&timestamp, &now);
    std::array<char, 32> stamp{};
    std::strftime(stamp.data(), stamp.size(), "%Y-%m-%dT%H:%M:%S%z", &now);
    // Created with mode 0600, like the one curl writes to: it is the same file.
    const int fd = open(error_log_.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);
    if (fd < 0)
        return;
    const std::string line = std::string(stamp.data()) + " vkeep: " + message + '\n';
    [[maybe_unused]] const ssize_t written = write(fd, line.data(), line.size());
    close(fd);
}
