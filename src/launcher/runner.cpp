#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>

#include <sys/resource.h>
#include <unistd.h>

namespace {

bool applyLimit(int resource, rlim_t soft, rlim_t hard, const char* name) {
    rlimit limit{};
    limit.rlim_cur = soft;
    limit.rlim_max = hard;

    if (setrlimit(resource, &limit) == -1) {
        std::cerr << "SafeRun runner: could not set " << name
                  << ": " << std::strerror(errno) << '\n';
        return false;
    }

    return true;
}

bool parseLimit(const char* value, rlim_t& result) {
    char* end = nullptr;
    errno = 0;
    unsigned long long parsed = std::strtoull(value, &end, 10);

    if (errno != 0 || end == value || *end != '\0') {
        return false;
    }

    result = static_cast<rlim_t>(parsed);
    return true;
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc != 5) {
        std::cerr << "SafeRun runner: invalid arguments\n";
        return 125;
    }

    rlim_t cpuSeconds = 0;
    rlim_t fileSizeBytes = 0;
    rlim_t openFiles = 0;

    if (!parseLimit(argv[1], cpuSeconds) ||
        !parseLimit(argv[2], fileSizeBytes) ||
        !parseLimit(argv[3], openFiles) ||
        cpuSeconds == 0 || fileSizeBytes == 0 || openFiles < 3) {
        std::cerr << "SafeRun runner: invalid resource limit values\n";
        return 125;
    }

    if (!applyLimit(RLIMIT_CPU, cpuSeconds, cpuSeconds + 1, "CPU time") ||
        !applyLimit(RLIMIT_FSIZE, fileSizeBytes, fileSizeBytes, "file size") ||
        !applyLimit(RLIMIT_NOFILE, openFiles, openFiles, "open files")) {
        return 125;
    }

    char* const programArguments[] = {
        argv[4],
        nullptr
    };

    execv(argv[4], programArguments);

    std::cerr << "SafeRun runner: exec failed: "
              << std::strerror(errno) << '\n';
    return 127;
}
