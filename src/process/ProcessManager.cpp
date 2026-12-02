#include "process/ProcessManager.h"

#include <cerrno>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <string>

extern char** environ;

#ifndef SAFERUN_RUNNER_PATH
#define SAFERUN_RUNNER_PATH "saferun-runner"
#endif

namespace {

bool setNonBlocking(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    return flags != -1 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) != -1;
}

bool writeAll(int fd, const std::string& data) {
    std::size_t offset = 0;

    while (offset < data.size()) {
        ssize_t count = write(fd, data.data() + offset, data.size() - offset);

        if (count > 0) {
            offset += static_cast<std::size_t>(count);
        } else if (count == -1 && errno == EINTR) {
            continue;
        } else {
            return false;
        }
    }

    return true;
}

void closeIfOpen(int& fd) {
    if (fd >= 0) {
        close(fd);
        fd = -1;
    }
}

void terminateProcessGroup(pid_t pid) {
    // The child is started in a new process group. Negative PID targets it.
    if (kill(-pid, SIGKILL) == -1 && errno != ESRCH) {
        kill(pid, SIGKILL);
    }
}

void appendCapped(
    std::string& destination,
    const char* data,
    std::size_t count,
    std::size_t& totalBytes,
    std::size_t limit,
    bool& exceeded
) {
    const std::size_t remaining =
        totalBytes < limit ? limit - totalBytes : 0;

    const std::size_t keep = std::min(remaining, count);
    destination.append(data, keep);
    totalBytes += keep;

    if (keep < count) {
        exceeded = true;
    }
}

void drainPipe(
    int& fd,
    std::string& destination,
    std::size_t& totalBytes,
    std::size_t outputLimit,
    bool& outputLimitExceeded,
    std::string& errorMessage
) {
    std::array<char, 8192> buffer{};

    while (fd >= 0) {
        ssize_t count = read(fd, buffer.data(), buffer.size());

        if (count > 0) {
            appendCapped(
                destination,
                buffer.data(),
                static_cast<std::size_t>(count),
                totalBytes,
                outputLimit,
                outputLimitExceeded
            );
        } else if (count == 0) {
            closeIfOpen(fd);
            return;
        } else if (errno == EINTR) {
            continue;
        } else if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return;
        } else {
            errorMessage = "Failed to read child output: " +
                           std::string(std::strerror(errno));
            closeIfOpen(fd);
            return;
        }
    }
}

} // namespace

ExecutionResult ProcessManager::run(
    const std::string& executablePath,
    const std::string& input,
    const ExecutionOptions& options
) const {
    ExecutionResult result;

    if (options.timeoutMilliseconds <= 0) {
        result.errorMessage = "Timeout must be greater than zero";
        return result;
    }

    if (options.maxOutputBytes == 0 ||
        options.maxFileSizeBytes == 0 ||
        options.maxOpenFiles < 3) {
        result.errorMessage = "Resource limits must be positive (open files >= 3)";
        return result;
    }

    char inputPath[] = "/tmp/saferun_input_XXXXXX";
    int inputFd = mkstemp(inputPath);

    if (inputFd == -1) {
        result.errorMessage =
            "Could not create input file: " + std::string(std::strerror(errno));
        return result;
    }

    bool inputReady = writeAll(inputFd, input);
    int savedErrno = errno;
    if (!inputReady) {
        close(inputFd);
        unlink(inputPath);
        result.errorMessage =
            "Could not write program input: " + std::string(std::strerror(savedErrno));
        return result;
    }

    if (lseek(inputFd, 0, SEEK_SET) == -1) {
        result.errorMessage =
            "Could not rewind input file: " + std::string(std::strerror(errno));
        close(inputFd);
        unlink(inputPath);
        return result;
    }

    int stdoutPipe[2] = {-1, -1};
    int stderrPipe[2] = {-1, -1};

    if (pipe(stdoutPipe) == -1 || pipe(stderrPipe) == -1) {
        result.errorMessage =
            "Could not create output pipes: " + std::string(std::strerror(errno));
        close(inputFd);
        unlink(inputPath);
        closeIfOpen(stdoutPipe[0]);
        closeIfOpen(stdoutPipe[1]);
        closeIfOpen(stderrPipe[0]);
        closeIfOpen(stderrPipe[1]);
        return result;
    }

    posix_spawn_file_actions_t actions;
    int actionError = posix_spawn_file_actions_init(&actions);
    const bool actionsReady = (actionError == 0);

    if (actionError == 0) {
        actionError = posix_spawn_file_actions_adddup2(
            &actions, inputFd, STDIN_FILENO);
    }
    if (actionError == 0) {
        actionError = posix_spawn_file_actions_adddup2(
            &actions, stdoutPipe[1], STDOUT_FILENO);
    }
    if (actionError == 0) {
        actionError = posix_spawn_file_actions_adddup2(
            &actions, stderrPipe[1], STDERR_FILENO);
    }

    const int descriptors[] = {
        inputFd, stdoutPipe[0], stdoutPipe[1], stderrPipe[0], stderrPipe[1]
    };

    for (int descriptor : descriptors) {
        if (actionError == 0) {
            actionError = posix_spawn_file_actions_addclose(&actions, descriptor);
        }
    }

    posix_spawnattr_t attributes;
    bool attributesReady = false;

    if (actionError == 0) {
        actionError = posix_spawnattr_init(&attributes);
        attributesReady = (actionError == 0);
    }

    if (actionError == 0) {
        short spawnFlags = POSIX_SPAWN_SETPGROUP;
#ifdef POSIX_SPAWN_CLOEXEC_DEFAULT
        // On macOS, close unrelated inherited descriptors at exec time.
        spawnFlags = static_cast<short>(
            spawnFlags | POSIX_SPAWN_CLOEXEC_DEFAULT);
#endif
        actionError = posix_spawnattr_setflags(&attributes, spawnFlags);
    }
    if (actionError == 0) {
        actionError = posix_spawnattr_setpgroup(&attributes, 0);
    }

    if (actionError != 0) {
        if (attributesReady) {
            posix_spawnattr_destroy(&attributes);
        }
        if (actionsReady) {
            posix_spawn_file_actions_destroy(&actions);
        }
        close(inputFd);
        unlink(inputPath);
        closeIfOpen(stdoutPipe[0]);
        closeIfOpen(stdoutPipe[1]);
        closeIfOpen(stderrPipe[0]);
        closeIfOpen(stderrPipe[1]);
        result.errorMessage =
            "Could not configure child process: " +
            std::string(std::strerror(actionError));
        return result;
    }

    const unsigned long long cpuSeconds =
        std::max<unsigned long long>(
            1,
            static_cast<unsigned long long>(options.timeoutMilliseconds) / 1000
        );

    const std::string cpuLimit = std::to_string(cpuSeconds);
    const std::string fileLimit = std::to_string(options.maxFileSizeBytes);
    const std::string descriptorLimit = std::to_string(options.maxOpenFiles);

    char* arguments[] = {
        const_cast<char*>(SAFERUN_RUNNER_PATH),
        const_cast<char*>(cpuLimit.c_str()),
        const_cast<char*>(fileLimit.c_str()),
        const_cast<char*>(descriptorLimit.c_str()),
        const_cast<char*>(executablePath.c_str()),
        nullptr
    };

    char* childEnvironment[] = {
        const_cast<char*>("PATH=/usr/bin:/bin:/usr/sbin:/sbin"),
        const_cast<char*>("LANG=C"),
        const_cast<char*>("LC_ALL=C"),
        const_cast<char*>("TMPDIR=/tmp"),
        nullptr
    };

    pid_t childPid = -1;
    const auto startTime = std::chrono::steady_clock::now();

    int spawnError = posix_spawn(
        &childPid,
        SAFERUN_RUNNER_PATH,
        &actions,
        &attributes,
        arguments,
        childEnvironment
    );

    posix_spawnattr_destroy(&attributes);
    posix_spawn_file_actions_destroy(&actions);

    close(inputFd);
    unlink(inputPath);
    closeIfOpen(stdoutPipe[1]);
    closeIfOpen(stderrPipe[1]);

    if (spawnError != 0) {
        closeIfOpen(stdoutPipe[0]);
        closeIfOpen(stderrPipe[0]);
        result.errorMessage =
            "Could not start submission: " +
            std::string(std::strerror(spawnError));
        return result;
    }

    if (!setNonBlocking(stdoutPipe[0]) || !setNonBlocking(stderrPipe[0])) {
        result.errorMessage =
            "Could not configure output pipes: " + std::string(std::strerror(errno));
        terminateProcessGroup(childPid);
        int status = 0;
        while (waitpid(childPid, &status, 0) == -1 && errno == EINTR) {}
        closeIfOpen(stdoutPipe[0]);
        closeIfOpen(stderrPipe[0]);
        return result;
    }

    bool childReaped = false;
    bool outputLimitExceeded = false;
    int childStatus = 0;
    std::size_t totalOutputBytes = 0;
    rusage childUsage{};

    const auto deadline =
        startTime + std::chrono::milliseconds(options.timeoutMilliseconds);

    while (stdoutPipe[0] >= 0 || stderrPipe[0] >= 0 || !childReaped) {
        if (!childReaped) {
            pid_t waitResult = wait4(childPid, &childStatus, WNOHANG, &childUsage);

            if (waitResult == childPid) {
                childReaped = true;
            } else if (waitResult == -1 && errno != EINTR) {
                result.errorMessage =
                    "wait4 failed: " + std::string(std::strerror(errno));
                terminateProcessGroup(childPid);
                break;
            }
        }

        const auto now = std::chrono::steady_clock::now();

        if (now >= deadline && (!childReaped ||
                                stdoutPipe[0] >= 0 ||
                                stderrPipe[0] >= 0)) {
            result.timedOut = true;
            terminateProcessGroup(childPid);
            break;
        }

        pollfd descriptors[2]{};
        nfds_t descriptorCount = 0;

        if (stdoutPipe[0] >= 0) {
            descriptors[descriptorCount++] = {stdoutPipe[0], POLLIN | POLLHUP, 0};
        }
        if (stderrPipe[0] >= 0) {
            descriptors[descriptorCount++] = {stderrPipe[0], POLLIN | POLLHUP, 0};
        }

        if (descriptorCount > 0) {
            int pollResult = poll(descriptors, descriptorCount, 10);
            if (pollResult == -1 && errno != EINTR) {
                result.errorMessage =
                    "poll failed: " + std::string(std::strerror(errno));
                terminateProcessGroup(childPid);
                break;
            }
        } else if (!childReaped) {
            usleep(10000);
        }

        drainPipe(
            stdoutPipe[0],
            result.standardOutput,
            totalOutputBytes,
            options.maxOutputBytes,
            outputLimitExceeded,
            result.errorMessage
        );

        drainPipe(
            stderrPipe[0],
            result.standardError,
            totalOutputBytes,
            options.maxOutputBytes,
            outputLimitExceeded,
            result.errorMessage
        );

        if (outputLimitExceeded) {
            result.outputLimitExceeded = true;
            terminateProcessGroup(childPid);
            break;
        }
    }

    if (!childReaped) {
        while (true) {
            pid_t waitResult = wait4(childPid, &childStatus, 0, &childUsage);
            if (waitResult == childPid) {
                childReaped = true;
                break;
            }
            if (waitResult == -1 && errno == EINTR) {
                continue;
            }
            if (waitResult == -1) {
                if (result.errorMessage.empty()) {
                    result.errorMessage =
                        "Could not reap submission process: " +
                        std::string(std::strerror(errno));
                }
                break;
            }
        }
    }

    // A descendant may have inherited a pipe. Close our descriptors after
    // the group is terminated so the parent never waits indefinitely.
    closeIfOpen(stdoutPipe[0]);
    closeIfOpen(stderrPipe[0]);

    const auto endTime = std::chrono::steady_clock::now();
    result.resourceUsage.wallTimeMs =
        std::chrono::duration<double, std::milli>(endTime - startTime).count();

    if (childReaped) {
        ResourceMonitor monitor;
        monitor.record(childUsage);
        result.resourceUsage.cpuTimeMs = monitor.getUsage().cpuTimeMs;
        result.resourceUsage.peakMemoryBytes =
            monitor.getUsage().peakMemoryBytes;
        result.resourceUsage.available = monitor.getUsage().available;
    }

    if (childReaped && WIFSIGNALED(childStatus) &&
        WTERMSIG(childStatus) == SIGXCPU) {
        result.timedOut = true;
    }

    if (!result.timedOut && !result.outputLimitExceeded &&
        result.errorMessage.empty() && childReaped) {
        if (WIFEXITED(childStatus)) {
            result.exitCode = WEXITSTATUS(childStatus);
            result.success = (result.exitCode == 0);
        } else if (WIFSIGNALED(childStatus)) {
            result.exitCode = -WTERMSIG(childStatus);
        }
    }

    return result;
}
