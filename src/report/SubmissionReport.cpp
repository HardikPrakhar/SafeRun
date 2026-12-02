#include "report/SubmissionReport.h"

#include <cstdint>
#include <iomanip>
#include <iostream>
#include <string>

void SubmissionReport::display(const EvaluationSummary& summary) const {
    double totalCpuTime = 0.0;
    std::uint64_t maximumMemory = 0;

    std::cout << "\n";
    std::cout << "===============================================================\n";
    std::cout << "                         SAFERUN REPORT\n";
    std::cout << "===============================================================\n";
    std::cout << std::left
              << std::setw(8) << "Test"
              << std::setw(24) << "Verdict"
              << std::right
              << std::setw(12) << "Wall(ms)"
              << std::setw(12) << "CPU(ms)"
              << std::setw(14) << "Memory(MB)" << "\n";
    std::cout << "---------------------------------------------------------------\n";

    for (const TestCaseResult& result : summary.results) {
        const ResourceUsage& usage = result.resourceUsage;
        totalCpuTime += usage.cpuTimeMs;
        if (usage.peakMemoryBytes > maximumMemory) {
            maximumMemory = usage.peakMemoryBytes;
        }

        std::string label = std::to_string(result.testNumber);
        std::cout << std::left
                  << std::setw(8) << label
                  << std::setw(24)
                  << TestEvaluator::verdictToString(result.verdict)
                  << std::right << std::fixed << std::setprecision(2)
                  << std::setw(12) << usage.wallTimeMs
                  << std::setw(12) << usage.cpuTimeMs;

        if (usage.available) {
            std::cout << std::setw(14)
                      << usage.peakMemoryBytes / (1024.0 * 1024.0);
        } else {
            std::cout << std::setw(14) << "N/A";
        }
        std::cout << "\n";

        if (!result.errorMessage.empty()) {
            std::cout << "  Details: " << result.errorMessage << "\n";
        }
    }

    std::cout << "---------------------------------------------------------------\n";
    std::cout << "Passed tests : " << summary.passedTests
              << "/" << summary.totalTests << "\n";
    std::cout << "Total wall   : " << std::fixed << std::setprecision(2)
              << summary.totalWallTimeMs << " ms\n";
    std::cout << "Total CPU    : " << totalCpuTime << " ms\n";

    if (maximumMemory > 0) {
        std::cout << "Peak memory  : "
                  << maximumMemory / (1024.0 * 1024.0) << " MB\n";
    } else {
        std::cout << "Peak memory  : N/A\n";
    }

    std::cout << "Verdict      : "
              << TestEvaluator::verdictToString(summary.overallVerdict)
              << "\n";
    std::cout << "===============================================================\n";
}
