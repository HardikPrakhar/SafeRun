#ifndef SAFERUN_TEST_EVALUATOR_H
#define SAFERUN_TEST_EVALUATOR_H

#include <string>
#include <vector>

#include "process/ProcessManager.h"

struct TestCase {
    std::string name;
    std::string input;
    std::string expectedOutput;
};

enum class Verdict {
    Accepted,
    WrongAnswer,
    CompilationError,
    RuntimeError,
    TimeLimitExceeded,
    OutputLimitExceeded,
    InternalError
};

struct TestCaseResult {
    int testNumber = 0;
    std::string testName;
    Verdict verdict = Verdict::InternalError;
    std::string actualOutput;
    std::string expectedOutput;
    std::string errorMessage;
    ResourceUsage resourceUsage;
};

struct EvaluationSummary {
    int totalTests = 0;
    int passedTests = 0;
    double totalWallTimeMs = 0.0;
    Verdict overallVerdict = Verdict::Accepted;
    std::vector<TestCaseResult> results;
};

class TestEvaluator {
public:
    EvaluationSummary evaluate(
        const std::string& executablePath,
        const std::vector<TestCase>& testCases,
        const ExecutionOptions& options,
        std::size_t workerCount = 1
    ) const;

    static std::string verdictToString(Verdict verdict);

private:
    static bool outputsMatch(
        const std::string& actual,
        const std::string& expected
    );
};

#endif
