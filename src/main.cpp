#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#include <unistd.h>

#include "compiler/Compiler.h"
#include "evaluator/TestEvaluator.h"
#include "logging/Logger.h"
#include "report/SubmissionReport.h"

namespace fs = std::filesystem;

namespace {

void printHelp() {
    std::cout
        << "SafeRun - Native macOS code execution engine\n\n"
        << "Usage:\n"
        << "  saferun help\n"
        << "  saferun submit <source.cpp> [test_directory] [timeout_ms] [workers]\n"
        << "  saferun history\n\n"
        << "Examples:\n"
        << "  ./build/saferun submit examples/sum.cpp\n"
        << "  ./build/saferun submit examples/sum.cpp tests 1000\n"
        << "  ./build/saferun submit examples/sum.cpp tests 1000 4\n"
        << "  ./build/saferun history\n\n"
        << "Defaults: test directory = tests, timeout = 2000 ms, workers = 1\n"
        << "Output cap: 1 MiB combined stdout and stderr per test.\n";
}

std::string readFile(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);

    if (!file) {
        throw std::runtime_error("Cannot open file: " + path.string());
    }

    std::ostringstream contents;
    contents << file.rdbuf();

    if (file.bad()) {
        throw std::runtime_error("Error while reading: " + path.string());
    }

    return contents.str();
}

std::vector<TestCase> loadTestCases(const fs::path& directory) {
    if (!fs::exists(directory) || !fs::is_directory(directory)) {
        throw std::runtime_error(
            "Test directory does not exist: " + directory.string());
    }

    std::vector<fs::path> inputFiles;

    for (const auto& entry : fs::directory_iterator(directory)) {
        if (entry.is_regular_file() && entry.path().extension() == ".in") {
            inputFiles.push_back(entry.path());
        }
    }

    std::sort(inputFiles.begin(), inputFiles.end());

    std::vector<TestCase> testCases;
    for (const fs::path& inputPath : inputFiles) {
        fs::path outputPath = inputPath;
        outputPath.replace_extension(".out");

        if (!fs::exists(outputPath) || !fs::is_regular_file(outputPath)) {
            throw std::runtime_error(
                "Missing expected output file: " + outputPath.string());
        }

        TestCase test;
        test.name = inputPath.stem().string();
        test.input = readFile(inputPath);
        test.expectedOutput = readFile(outputPath);
        testCases.push_back(std::move(test));
    }

    if (testCases.empty()) {
        throw std::runtime_error(
            "No test cases found. Add matching .in and .out files.");
    }

    return testCases;
}

int parsePositiveInteger(const char* value, const std::string& label) {
    std::size_t parsed = 0;
    int number = 0;

    try {
        number = std::stoi(value, &parsed);
    } catch (...) {
        throw std::runtime_error(label + " must be a positive integer.");
    }

    if (parsed != std::string(value).size() || number <= 0) {
        throw std::runtime_error(label + " must be a positive integer.");
    }

    return number;
}

int runSubmission(int argc, char* argv[]) {
    if (argc < 3 || argc > 6) {
        printHelp();
        return 1;
    }

    const std::string sourcePath = argv[2];
    const fs::path testDirectory = argc >= 4 ? argv[3] : "tests";

    ExecutionOptions options;
    options.timeoutMilliseconds =
        argc >= 5 ? parsePositiveInteger(argv[4], "Timeout") : 2000;

    const std::size_t workers =
        argc >= 6
            ? static_cast<std::size_t>(parsePositiveInteger(argv[5], "Worker count"))
            : 1;

    if (workers > 16) {
        throw std::runtime_error("Worker count cannot exceed 16.");
    }

    fs::create_directories("submissions");
    fs::create_directories("logs");

    const fs::path executablePath =
        fs::absolute(fs::path("submissions") /
                     ("program-" + std::to_string(getpid())));

    std::cout << "\n[1/3] COMPILATION\n"
              << "----------------------------------------\n";

    Compiler compiler;
    CompileResult compileResult =
        compiler.compile(sourcePath, executablePath.string());

    Logger logger;

    if (!compileResult.success) {
        std::cout << "Compilation Error\n"
                  << compileResult.errorMessage << "\n";
        const std::string logPath =
            logger.writeCompilationFailure(sourcePath, compileResult.errorMessage);
        if (!logPath.empty()) {
            std::cout << "Log saved to: " << logPath << "\n";
        }
        return 1;
    }

    std::cout << "Compilation successful.\n";

    std::cout << "\n[2/3] LOADING TEST CASES\n"
              << "----------------------------------------\n";

    std::vector<TestCase> testCases = loadTestCases(testDirectory);
    std::cout << "Loaded " << testCases.size() << " test cases.\n";

    std::cout << "\n[3/3] RUNNING SUBMISSION\n"
              << "----------------------------------------\n"
              << "Workers: " << workers
              << " | Timeout per test: " << options.timeoutMilliseconds
              << " ms\n";

    TestEvaluator evaluator;
    EvaluationSummary summary =
        evaluator.evaluate(executablePath.string(), testCases, options, workers);

    SubmissionReport report;
    report.display(summary);

    const std::string logPath = logger.writeEvaluation(sourcePath, summary);
    if (!logPath.empty()) {
        std::cout << "Execution log: " << logPath << "\n";
    }

    return summary.overallVerdict == Verdict::Accepted ? 0 : 1;
}

} // namespace

int main(int argc, char* argv[]) {
    try {
        if (argc < 2 || std::string(argv[1]) == "help" ||
            std::string(argv[1]) == "--help" ||
            std::string(argv[1]) == "-h") {
            printHelp();
            return 0;
        }

        const std::string command = argv[1];

        if (command == "submit") {
            return runSubmission(argc, argv);
        }

        if (command == "history") {
            Logger().showHistory();
            return 0;
        }

        std::cerr << "Unknown command: " << command << "\n\n";
        printHelp();
        return 1;
    } catch (const std::exception& error) {
        std::cerr << "SafeRun error: " << error.what() << "\n";
        return 1;
    }
}
