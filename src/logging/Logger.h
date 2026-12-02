#ifndef SAFERUN_LOGGER_H
#define SAFERUN_LOGGER_H

#include <string>

#include "evaluator/TestEvaluator.h"

class Logger {
public:
    explicit Logger(std::string directory = "logs");

    std::string writeCompilationFailure(
        const std::string& sourcePath,
        const std::string& compilerOutput
    ) const;

    std::string writeEvaluation(
        const std::string& sourcePath,
        const EvaluationSummary& summary
    ) const;

    void showHistory() const;

private:
    std::string directory_;

    std::string createLogPath() const;
};

#endif
