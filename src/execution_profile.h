#pragma once

#include <cstdio>
#include <cstdlib>
#include <cstring>

// Host policy, independent of A5/game state. Diagnostic mode must be explicit.
enum class ExecutionProfile { Authentic, Diagnostic };
inline ExecutionProfile g_execution_profile = ExecutionProfile::Authentic;
inline constexpr int kAuthenticityBlocked = 3;

inline bool set_execution_profile(const char* name) {
    if (std::strcmp(name, "authentic") == 0)
        g_execution_profile = ExecutionProfile::Authentic;
    else if (std::strcmp(name, "diagnostic") == 0)
        g_execution_profile = ExecutionProfile::Diagnostic;
    else
        return false;
    return true;
}

// Fail before entering a route containing any known partial implementation.
// Do not skip the operation and continue: that would itself be a semantic stub.
inline void require_diagnostic_path(const char* path) {
    if (g_execution_profile == ExecutionProfile::Authentic) {
        std::fprintf(stderr,
            "Authentic profile blocked: %s contains fabricated, semantic-stub, "
            "or known-partial paths. Use --profile=diagnostic for development.\n",
            path);
        std::exit(kAuthenticityBlocked);
    }
}
