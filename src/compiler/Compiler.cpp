#include "compiler/Compiler.h"

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <string>
#include <vector>

extern char** environ;

namespace {

std::string readLogFile(const char* path, std::size_t maxBytes) {
    int fd = open(path, O_RDONLY);
    if (fd == -1) {
        return {};
    }

    std::string output;
    std::array<char, 4096> buffer{};

    while (output.size() < maxBytes) {
        const std::size_t wanted =
            std::min(buffer.size(), maxBytes - output.size());

        ssize_t count = read(fd, buffer.data(), wanted);

        if (count > 0) {
            output.append(buffer.data(), static_cast<std::size_t>(count));
        } else if (count == -1 && errno == EINTR) {
            continue;
        } else {
            break;
        }
    }

    close(fd);
    return output;
}

} // namespace

CompileResult Compiler::compile(
    const std::string& sourcePath,
    const std::string& outputPath
) const {
    CompileResult result;
    result.executablePath = outputPath;

    if (access(sourcePath.c_str(), R_OK) != 0) {
        result.errorMessage =
            "Source file is not readable: " + std::string(std::strerror(errno));
        return result;
    }

    // Avoid accidentally running an executable left by an earlier submission.
    unlink(outputPath.c_str());

    char logPath[] = "/tmp/saferun_compile_XXXXXX";
    int logFd = mkstemp(logPath);

    if (logFd == -1) {
        result.errorMessage =
            "Could not create compiler log: " + std::string(std::strerror(errno));
        return result;
    }

    std::vector<char*> arguments = {
        const_cast<char*>("clang++"),
        const_cast<char*>("-std=c++17"),
        const_cast<char*>("-O2"),
        const_cast<char*>("-Wall"),
        const_cast<char*>("-Wextra"),
        const_cast<char*>("-pedantic"),
        const_cast<char*>(sourcePath.c_str()),
        const_cast<char*>("-o"),
        const_cast<char*>(outputPath.c_str()),
        nullptr
    };

    posix_spawn_file_actions_t actions;
    int actionError = posix_spawn_file_actions_init(&actions);
    const bool actionsReady = (actionError == 0);

    if (actionError == 0) {
        actionError = posix_spawn_file_actions_adddup2(
            &actions, logFd, STDOUT_FILENO);
    }
    if (actionError == 0) {
        actionError = posix_spawn_file_actions_adddup2(
            &actions, logFd, STDERR_FILENO);
    }
    if (actionError == 0) {
        actionError = posix_spawn_file_actions_addclose(&actions, logFd);
    }

    if (actionError != 0) {
        if (actionsReady) {
            posix_spawn_file_actions_destroy(&actions);
        }
        close(logFd);
        unlink(logPath);
        result.errorMessage =
            "Could not configure compiler process: " +
            std::string(std::strerror(actionError));
        return result;
    }

    pid_t compilerPid = -1;
    int spawnError = posix_spawnp(
        &compilerPid,
        "clang++",
        &actions,
        nullptr,
        arguments.data(),
        environ
    );

    posix_spawn_file_actions_destroy(&actions);
    close(logFd);

    if (spawnError != 0) {
        unlink(logPath);
        result.errorMessage =
            "Could not launch clang++: " + std::string(std::strerror(spawnError));
        return result;
    }

    int status = 0;
    pid_t waitResult;

    do {
        waitResult = waitpid(compilerPid, &status, 0);
    } while (waitResult == -1 && errno == EINTR);

    result.errorMessage = readLogFile(logPath, 1024 * 1024);
    unlink(logPath);

    if (waitResult == -1) {
        unlink(outputPath.c_str());
        result.errorMessage =
            "Could not wait for compiler: " + std::string(std::strerror(errno));
        return result;
    }

    if (WIFEXITED(status) && WEXITSTATUS(status) == 0) {
        result.success = true;
        result.errorMessage.clear();
    } else {
        unlink(outputPath.c_str());
        if (result.errorMessage.empty()) {
            result.errorMessage = "Compiler exited unsuccessfully.";
        }
    }

    return result;
}
