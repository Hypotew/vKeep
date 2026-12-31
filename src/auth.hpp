#pragma once

#include <string>

class Frontend;

enum class AuthOutcome { Success, Denied, Failed };

struct AuthResult {
    AuthOutcome outcome;
    std::string detail; // explanation if outcome is Failed
};

// Without the PAM service, nobody could unlock: check this before locking.
bool pam_service_available();

AuthResult authenticate(const std::string& user, const std::string& tty, Frontend& frontend);
