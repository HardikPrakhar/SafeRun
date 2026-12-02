#ifndef SAFERUN_COMPILER_H
#define SAFERUN_COMPILER_H

#include <string>

struct CompileResult {
    bool success = false;
    std::string executablePath;
    std::string errorMessage;
};

class Compiler {
public:
    CompileResult compile(
        const std::string& sourcePath,
        const std::string& outputPath
    ) const;
};

#endif
