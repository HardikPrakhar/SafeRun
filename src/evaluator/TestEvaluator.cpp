#include "evaluator/TestEvaluator.h"

#include "scheduler/WorkerPool.h"

#include <sstream>
#include <future>
#include <utility>
#include <chrono>

bool TestEvaluator::outputsMatch(
    const std::string& actual,
    const std::string& expected
) {
    std::istringstream actualStream(actual);
    std::istringstream expectedStream(expected);

    std::string actualToken;
    std::string expectedToken;

    while (true) {
        const bool hasActual = static_cast<bool>(actualStream >> actualToken);
        const bool hasExpected = static_cast<bool>(expectedStream >> expectedToken);

        if (hasActual != hasExpected) {
            return false;
        }

        if (!hasActual) {
            return true;
        }

        if (actualToken != expectedToken) {
            return false;
        }
    }
}

std::string TestEvaluator::verdictToString(Verdict verdict) {
    switch (verdict) {
        case Verdict::Accepted: return "Accepted";
        case Verdict::WrongAnswer: return "Wrong Answer";
        case Verdict::CompilationError: return "Compilation Error";
        case Verdict::RuntimeError: return "Runtime Error";
        case Verdict::TimeLimitExceeded: return "Time Limit Exceeded";
        case Verdict::OutputLimitExceeded: return "Output Limit Exceeded";
        case Verdict::InternalError: return "Internal Error";
    }
    return "Unknown";
}

EvaluationSummary TestEvaluator::evaluate(
    const std::string& executablePath,
    const std::vector<TestCase>& testCases,
    const ExecutionOptions& options,
    std::size_t workerCount
) const {
    EvaluationSummary summary;
    summary.totalTests = static_cast<int>(testCases.size());
    const auto evaluationStart = std::chrono::steady_clock::now();

    if (testCases.empty()) {
        summary.overallVerdict = Verdict::InternalError;
        return summary;
    }

    WorkerPool pool(workerCount);
    std::vector<std::future<TestCaseResult>> pending;
    pending.reserve(testCases.size());

    for (std::size_t i = 0; i < testCases.size(); ++i) {
        const TestCase test = testCases[i];

        pending.push_back(pool.submit([i, test, executablePath, options] {
            TestCaseResult result;
            result.testNumber = static_cast<int>(i + 1);
            result.testName = test.name;
            result.expectedOutput = test.expectedOutput;

            ProcessManager manager;
            ExecutionResult execution =
                manager.run(executablePath, test.input, options);

            result.actualOutput = std::move(execution.standardOutput);
            result.resourceUsage = execution.resourceUsage;

            if (execution.timedOut) {
                result.verdict = Verdict::TimeLimitExceeded;
            } else if (execution.outputLimitExceeded) {
                result.verdict = Verdict::OutputLimitExceeded;
            } else if (!execution.errorMessage.empty()) {
                result.verdict = Verdict::InternalError;
                result.errorMessage = execution.errorMessage;
            } else if (!execution.success) {
                result.verdict = Verdict::RuntimeError;
                result.errorMessage = execution.standardError;

                if (result.errorMessage.empty() && execution.exitCode < 0) {
                    result.errorMessage =
                        "Process terminated by signal " +
                        std::to_string(-execution.exitCode);
                } else if (result.errorMessage.empty()) {
                    result.errorMessage =
                        "Program exited with code " +
                        std::to_string(execution.exitCode);
                }
            } else if (!outputsMatch(
                           result.actualOutput,
                           test.expectedOutput)) {
                result.verdict = Verdict::WrongAnswer;
            } else {
                result.verdict = Verdict::Accepted;
            }

            return result;
        }));
    }

    summary.results.reserve(pending.size());

    for (std::future<TestCaseResult>& future : pending) {
        summary.results.push_back(future.get());
    }

    for (const TestCaseResult& result : summary.results) {
        if (result.verdict == Verdict::Accepted) {
            ++summary.passedTests;
        } else if (summary.overallVerdict == Verdict::Accepted) {
            summary.overallVerdict = result.verdict;
        }
    }

    summary.totalWallTimeMs =
        std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - evaluationStart
        ).count();

    return summary;
}
