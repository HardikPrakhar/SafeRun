#ifndef SAFERUN_SUBMISSION_REPORT_H
#define SAFERUN_SUBMISSION_REPORT_H

#include "evaluator/TestEvaluator.h"

class SubmissionReport {
public:
    void display(const EvaluationSummary& summary) const;
};

#endif
