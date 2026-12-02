# SafeRun

**SafeRun** is a native macOS C++ execution engine inspired by local online judges. It compiles a submitted C++17 program, runs it as a separate operating-system process, captures its output, enforces execution and output limits, checks test cases, and records a report.

It is an Operating Systems / systems-programming project focused on process management, file descriptors, signals, resource accounting, threads, and synchronization.

> **Security note:** SafeRun is an educational local execution prototype, not a security boundary for hostile code. Do not expose it as a public code-running service or run submissions you do not trust. macOS process groups and resource limits improve cleanup and resource control, but they do not provide complete filesystem, network, or kernel isolation.

## Features

- C++17 compilation through Apple Clang.
- Compiler invocation through `posix_spawnp` (no shell command construction).
- Child process creation through `posix_spawn`.
- Standard input, output, and error redirection with file descriptors.
- A new process group per submission; timeout cleanup signals the group.
- A small child environment (`PATH`, `LANG`, `LC_ALL`, and `TMPDIR`) and, on macOS versions that expose it, close-on-exec handling for unrelated inherited descriptors.
- Non-blocking output capture with `poll`.
- Wall-clock timeout and bounded combined stdout/stderr capture.
- Child CPU time and peak resident memory collected with `wait4`.
- Child resource limits applied by a tiny launcher process:
  - CPU time (`RLIMIT_CPU`), with a coarse seconds-based limit.
  - Maximum size of each regular file (`RLIMIT_FSIZE`).
  - Open file descriptor count (`RLIMIT_NOFILE`).
- Multiple `.in` / `.out` test cases.
- Whitespace-token output comparison.
- Bounded worker pool with a task queue, mutex, condition variables, and futures.
- JSON execution logs and a history command.
- Human-readable per-test and overall reports.

## Requirements

Target environment:

- macOS (Apple Silicon or Intel).
- Xcode Command Line Tools / Apple Clang.
- CMake 3.16 or newer.
- A C++17-capable compiler.
- Standard macOS POSIX interfaces.

No Docker, Linux VM, Homebrew library, or external C++ dependency is required.

The source uses `wait4`, which is available on macOS and returns resource usage for the reaped child. macOS reports `ru_maxrss` in bytes. On non-macOS systems, the source contains a conversion branch for local portability testing, but macOS is the target platform.

## Build

From the project root:

```bash
cmake -S . -B build
cmake --build build
```

The build creates two executables:

- `build/saferun` — command-line judge.
- `build/saferun-runner` — child launcher that applies supported `setrlimit` limits and then replaces itself with the submitted program using `execv`.

The path to the runner is embedded by CMake as a build-target path. Rebuild after moving the build directory.

## Usage

Show help:

```bash
./build/saferun help
```

Submit with the default `tests` directory, 2000 ms timeout, and one worker:

```bash
./build/saferun submit examples/sum.cpp
```

Choose a test directory and timeout:

```bash
./build/saferun submit examples/sum.cpp tests 1000
```

Run test cases concurrently with four worker threads:

```bash
./build/saferun submit examples/sum.cpp tests 1000 4
```

Show saved submissions:

```bash
./build/saferun history
```

### Test case format

Each test uses a matching pair:

```text
tests/
  case1.in
  case1.out
  case2.in
  case2.out
```

`case1.in` is passed to the program's standard input. The program's standard output is compared with `case1.out`.

The evaluator compares whitespace-separated tokens. Therefore `12`, ` 12 `, and `12\n` match. Token order and token values still matter. This is a common simple-judge comparison mode, not a strict byte-for-byte comparison.

## Example programs

| File | Expected behavior |
|---|---|
| `examples/sum.cpp` | Correct addition; Accepted |
| `examples/wrong_answer.cpp` | Multiplies instead of adding; Wrong Answer |
| `examples/infinite_loop.cpp` | Does not finish; Time Limit Exceeded |
| `examples/runtime_error.cpp` | Raises SIGSEGV; Runtime Error |
| `examples/large_output.cpp` | Exceeds the output cap; Output Limit Exceeded |
| `examples/empty_input.cpp` | Handles empty input |

Run the integration checks:

```bash
./scripts/test.sh
```

The script builds the project and exercises the main verdict paths. It does not claim to test macOS on a Linux machine; run it on your Mac for the final platform check.

## Architecture

```mermaid
flowchart TD
    A[CLI: saferun submit] --> B[Compiler]
    B -->|clang++ via posix_spawnp| C[Compiled executable]
    C --> D[TestEvaluator]
    D --> E[Bounded WorkerPool]
    E --> F[ProcessManager]
    F --> G[saferun-runner]
    G --> H[execv: submitted program]
    H --> I[stdin / stdout / stderr]
    F --> J[Timeout and process-group cleanup]
    F --> K[wait4 resource accounting]
    D --> L[Verdicts]
    L --> M[SubmissionReport]
    L --> N[JSON Logger]
```

## Modules

### Compiler

`src/compiler/`

- Checks that the source file is readable.
- Uses `posix_spawnp` to launch `clang++`.
- Passes compiler arguments directly as an argv array.
- Redirects compiler diagnostics to a temporary file.
- Removes a stale executable before compiling and removes failed output.

### ProcessManager

`src/process/`

- Creates a temporary input file and stdout/stderr pipes.
- Uses `posix_spawn` to start the runner in a new process group.
- Redirects the child's standard streams using spawn file actions.
- Uses non-blocking pipe reads and `poll`, so large output is drained while the child runs.
- Checks the wall-clock deadline.
- Kills the process group on timeout or output overflow.
- Reaps the direct child and removes temporary input data.

### Runner

`src/launcher/`

The runner is a small helper process. It sets limits in its own process context and then calls `execv`. `execv` replaces the runner image with the submitted executable while preserving the PID and resource limits.

The current limits are:
- CPU time: a coarse whole-seconds soft limit and one-second higher hard limit. An unhandled `SIGXCPU` is reported as Time Limit Exceeded.
- File size: 8 MiB per regular file.
- Open files: 64 descriptors.

The wall-clock timeout and output cap are enforced by the parent SafeRun process. `RLIMIT_FSIZE` does not cap pipe output; the parent-side output cap does that separately.

### ResourceMonitor

`src/resources/`

Uses the `rusage` structure returned by `wait4`:
- User CPU time.
- System CPU time.
- Peak resident set size.

Wall time is measured with `std::chrono::steady_clock`. CPU time is the sum of user and system time. On macOS, `ru_maxrss` is reported in bytes.

These values are measurements. They are not a precise live memory graph.

### TestEvaluator

`src/evaluator/`

Runs each test case as a separate process, maps process outcomes to verdicts, and compares tokenized output. It uses the worker pool to run tests concurrently when more than one worker is requested.

### WorkerPool

`src/scheduler/`

Implements a bounded producer-consumer queue:
- A fixed number of worker threads.
- A bounded queue.
- `std::mutex` protects shared queue state.
- `std::condition_variable` wakes workers and blocked producers.
- `std::packaged_task` and `std::future` return each test result.
- Destruction stops accepting new work, drains queued work, and joins workers.

This is application-level job scheduling. It is not a replacement for the macOS kernel scheduler, which schedules runnable threads on CPUs.

### SubmissionReport and Logger

`src/report/` formats the terminal report. `src/logging/` writes one JSON file per submission under `logs/` and lists recent log files through `history`.

## Operating Systems concepts demonstrated

| Concept | Where it appears |
|---|---|
| Process creation | `posix_spawn` in ProcessManager |
| Program replacement | `execv` in the runner |
| Parent-child lifecycle | `wait4` and child status handling |
| Process groups | `POSIX_SPAWN_SETPGROUP`, `kill(-pid, SIGKILL)` |
| Signals | SIGKILL for timeout/output-limit cleanup; SIGSEGV test |
| File descriptors | `dup2`, pipes, close, temporary input file |
| I/O multiplexing | `poll` and non-blocking reads |
| Resource accounting | `wait4`, `rusage`, `steady_clock` |
| Resource limits | `setrlimit` in the runner |
| Threads | WorkerPool |
| Mutual exclusion | `std::mutex` |
| Condition synchronization | `std::condition_variable` |
| Producer-consumer | Bounded task queue |
| Futures | Per-test result collection |
| File system | Test discovery, JSON logs, temporary files |

## Important limitations

1. **Not a secure sandbox.** A submission can still access files and network resources available to the user, subject to the user's macOS permissions. There is no full namespace, syscall, or network isolation.
2. **Memory is measured, not capped.** This version does not impose a per-process memory limit. macOS does not provide a simple portable `RLIMIT_AS` equivalent suitable for this project.
3. **CPU limit granularity is seconds.** `RLIMIT_CPU` is coarse. The millisecond wall timeout is the primary time limit.
4. **Process-group cleanup is best effort.** A process can deliberately create a new session/process group and escape the original group. Do not treat this as a hostile-code boundary.
5. **Output is capped in memory.** Combined stdout/stderr is limited to 1 MiB per test by default. Output beyond that cap is discarded and the process group is terminated.
6. **Working directory is inherited.** Programs run with the SafeRun process's current working directory.
7. **Concurrent tests share the same executable.** The executable is read-only during execution; each process receives independent input and output pipes.
8. **Compiler output is capped at 1 MiB.**

## Project layout

```text
safeRun/
├── CMakeLists.txt
├── README.md
├── .gitignore
├── examples/
├── tests/
├── scripts/
├── docs/
│   └── VIVA.md
├── submissions/
├── logs/
└── src/
    ├── main.cpp
    ├── compiler/
    ├── process/
    ├── launcher/
    ├── resources/
    ├── evaluator/
    ├── report/
    ├── scheduler/
    └── logging/
```

## Viva preparation

A longer question-and-answer sheet is available in [`docs/VIVA.md`](docs/VIVA.md).

**Why use `posix_spawn`?**  
It provides a structured way to create a child process and configure its file descriptors and process-group attributes without constructing a shell command. It also avoids shell parsing of submission paths.

**What does `wait4` do?**  
It waits for a selected child process and returns its termination status plus a `rusage` structure containing CPU and memory accounting.

**How is a timeout enforced?**  
The parent measures elapsed wall time with a monotonic clock. It polls the child and its output pipes. When the deadline expires, it sends SIGKILL to the child's process group and reaps the direct child.

**Why use a process group?**  
A process group lets the parent signal the child and ordinary descendants together. It is better cleanup than killing only one PID, although a deliberately detached descendant may escape.

**How are standard streams redirected?**  
Spawn file actions duplicate the input file onto descriptor 0, stdout pipe onto descriptor 1, and stderr pipe onto descriptor 2.

**How is memory measured?**  
`wait4` returns `ru_maxrss`, the child's peak resident set size. On macOS this value is in bytes.

**How does the worker pool work?**  
The main thread submits test jobs to a bounded queue. Worker threads wait on a condition variable, remove jobs under a mutex, execute them outside the lock, and fulfill futures with results.

**What is the producer-consumer relationship?**  
The CLI/evaluator produces jobs; worker threads consume jobs. A mutex protects the queue and condition variables coordinate queue availability and capacity.

**Is the worker pool the OS scheduler?**  
No. SafeRun schedules application jobs onto its own worker threads. The macOS kernel scheduler decides when those threads run on CPU cores.

**Why is this an OS project?**  
Its central functionality depends on process creation, process lifecycle management, signals, file descriptors, process groups, resource accounting, resource limits, I/O multiplexing, threads, and synchronization primitives.
# SafeRun
