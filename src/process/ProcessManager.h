#ifndef SAFERUN_PROCESS_MANAGER_H
#define SAFERUN_PROCESS_MANAGER_H

#include <cstddef>
#include <string>

#include "resources/ResourceMonitor.h"

struct ExecutionOptions {
    int timeoutMilliseconds = 2000;
    std::size_t maxOutputBytes = 1024 * 1024;
    std::size_t maxFileSizeBytes = 8 * 1024 * 1024;
    std::size_t maxOpenFiles = 64;
};

struct ExecutionResult {
    bool success = false;
    bool timedOut = false;
    bool outputLimitExceeded = false;
    int exitCode = -1;

    std::string standardOutput;
    std::string standardError;
    std::string errorMessage;

    ResourceUsage resourceUsage;
};

class ProcessManager {
public:
    ExecutionResult run(
        const std::string& executablePath,
        const std::string& input,
        const ExecutionOptions& options = {}
    ) const;
};

#endif
