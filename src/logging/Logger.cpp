#include "logging/Logger.h"

#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <vector>
#include <algorithm>

#include <unistd.h>

namespace fs = std::filesystem;

namespace {

std::string jsonEscape(const std::string& value) {
    std::ostringstream escaped;

    for (unsigned char character : value) {
        switch (character) {
            case '"': escaped << "\\\""; break;
            case '\\': escaped << "\\\\"; break;
            case '\b': escaped << "\\b"; break;
            case '\f': escaped << "\\f"; break;
            case '\n': escaped << "\\n"; break;
            case '\r': escaped << "\\r"; break;
            case '\t': escaped << "\\t"; break;
            default:
                if (character < 0x20) {
                    escaped << "\\u"
                            << std::hex << std::setw(4)
                            << std::setfill('0')
                            << static_cast<int>(character)
                            << std::dec;
                } else {
                    escaped << static_cast<char>(character);
                }
        }
    }

    return escaped.str();
}

std::string timestamp() {
    const auto now = std::chrono::system_clock::now();
    const auto milliseconds =
        std::chrono::duration_cast<std::chrono::milliseconds>(
            now.time_since_epoch()).count();

    std::time_t timeValue = std::chrono::system_clock::to_time_t(now);
    std::tm localTime{};
#if defined(_WIN32)
    localtime_s(&localTime, &timeValue);
#else
    localtime_r(&timeValue, &localTime);
#endif

    std::ostringstream output;
    output << std::put_time(&localTime, "%Y-%m-%dT%H:%M:%S")
           << "." << (milliseconds % 1000);
    return output.str();
}

} // namespace

Logger::Logger(std::string directory)
    : directory_(std::move(directory)) {}

std::string Logger::createLogPath() const {
    fs::create_directories(directory_);

    const auto now = std::chrono::system_clock::now();
    const auto milliseconds =
        std::chrono::duration_cast<std::chrono::milliseconds>(
            now.time_since_epoch()).count();

    fs::path path = fs::path(directory_) /
        ("run-" + std::to_string(milliseconds) + "-" +
         std::to_string(getpid()) + ".json");

    return path.string();
}

std::string Logger::writeCompilationFailure(
    const std::string& sourcePath,
    const std::string& compilerOutput
) const {
    const std::string path = createLogPath();
    std::ofstream file(path);

    if (!file) {
        return {};
    }

    file << "{\n"
         << "  \"timestamp\": \"" << jsonEscape(timestamp()) << "\",\n"
         << "  \"source\": \"" << jsonEscape(sourcePath) << "\",\n"
         << "  \"compile_success\": false,\n"
         << "  \"verdict\": \"Compilation Error\",\n"
         << "  \"compiler_output\": \"" << jsonEscape(compilerOutput) << "\"\n"
         << "}\n";

    return path;
}

std::string Logger::writeEvaluation(
    const std::string& sourcePath,
    const EvaluationSummary& summary
) const {
    const std::string path = createLogPath();
    std::ofstream file(path);

    if (!file) {
        return {};
    }

    file << "{\n"
         << "  \"timestamp\": \"" << jsonEscape(timestamp()) << "\",\n"
         << "  \"source\": \"" << jsonEscape(sourcePath) << "\",\n"
         << "  \"compile_success\": true,\n"
         << "  \"verdict\": \""
         << TestEvaluator::verdictToString(summary.overallVerdict) << "\",\n"
         << "  \"total_tests\": " << summary.totalTests << ",\n"
         << "  \"passed_tests\": " << summary.passedTests << ",\n"
         << "  \"total_wall_time_ms\": " << summary.totalWallTimeMs << ",\n"
         << "  \"tests\": [\n";

    for (std::size_t i = 0; i < summary.results.size(); ++i) {
        const TestCaseResult& result = summary.results[i];
        file << "    {\n"
             << "      \"number\": " << result.testNumber << ",\n"
             << "      \"name\": \"" << jsonEscape(result.testName) << "\",\n"
             << "      \"verdict\": \""
             << TestEvaluator::verdictToString(result.verdict) << "\",\n"
             << "      \"wall_time_ms\": "
             << result.resourceUsage.wallTimeMs << ",\n"
             << "      \"cpu_time_ms\": "
             << result.resourceUsage.cpuTimeMs << ",\n"
             << "      \"peak_memory_bytes\": "
             << result.resourceUsage.peakMemoryBytes << ",\n"
             << "      \"stdout\": \"" << jsonEscape(result.actualOutput) << "\",\n"
             << "      \"error\": \"" << jsonEscape(result.errorMessage) << "\"\n"
             << "    }";

        if (i + 1 != summary.results.size()) {
            file << ",";
        }
        file << "\n";
    }

    file << "  ]\n}\n";
    return path;
}

void Logger::showHistory() const {
    if (!fs::exists(directory_)) {
        std::cout << "No submission history yet.\n";
        return;
    }

    std::vector<fs::directory_entry> entries;
    for (const auto& entry : fs::directory_iterator(directory_)) {
        if (entry.is_regular_file() && entry.path().extension() == ".json") {
            entries.push_back(entry);
        }
    }

    std::sort(entries.begin(), entries.end(),
        [](const auto& left, const auto& right) {
            return left.path().filename().string() >
                   right.path().filename().string();
        });

    if (entries.empty()) {
        std::cout << "No submission history yet.\n";
        return;
    }

    std::cout << "Recent submissions:\n";
    const std::size_t count = std::min<std::size_t>(entries.size(), 20);

    for (std::size_t i = 0; i < count; ++i) {
        std::ifstream file(entries[i].path());
        std::string line;
        std::string source = "unknown";
        std::string verdict = "unknown";

        while (std::getline(file, line)) {
            if (line.find("\"source\"") != std::string::npos) {
                source = line;
            } else if (line.find("\"verdict\"") != std::string::npos) {
                verdict = line;
                break;
            }
        }

        std::cout << "\n" << entries[i].path().filename().string() << "\n"
                  << "  " << source << "\n"
                  << "  " << verdict << "\n";
    }
}
