cmake_minimum_required(VERSION 3.16)

project(SafeRun VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

add_executable(saferun-runner
    src/launcher/runner.cpp
)

target_compile_options(saferun-runner PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)

add_executable(saferun
    src/main.cpp
    src/compiler/Compiler.cpp
    src/process/ProcessManager.cpp
    src/evaluator/TestEvaluator.cpp
    src/resources/ResourceMonitor.cpp
    src/report/SubmissionReport.cpp
    src/scheduler/WorkerPool.cpp
    src/logging/Logger.cpp
)

target_include_directories(saferun PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_compile_definitions(saferun PRIVATE
    SAFERUN_RUNNER_PATH="$<TARGET_FILE:saferun-runner>"
)

target_link_libraries(saferun PRIVATE Threads::Threads)
add_dependencies(saferun saferun-runner)

target_compile_options(saferun PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)

if(APPLE)
    message(STATUS "Configuring SafeRun for native macOS")
else()
    message(STATUS "Non-macOS build: enabled for portability testing only")
endif()

enable_testing()
add_test(NAME saferun_help COMMAND saferun help)
set_tests_properties(saferun_help PROPERTIES
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
)
add_test(NAME saferun_accepted_submission
    COMMAND saferun submit
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/sum.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests"
        1000
        2
)
set_tests_properties(saferun_accepted_submission PROPERTIES
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
)
