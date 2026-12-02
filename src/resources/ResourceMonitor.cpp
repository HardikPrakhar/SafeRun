#include "resources/ResourceMonitor.h"

void ResourceMonitor::record(const rusage& usage) {
    const double userMs =
        usage.ru_utime.tv_sec * 1000.0 +
        usage.ru_utime.tv_usec / 1000.0;

    const double systemMs =
        usage.ru_stime.tv_sec * 1000.0 +
        usage.ru_stime.tv_usec / 1000.0;

    usage_.cpuTimeMs = userMs + systemMs;

#if defined(__APPLE__)
    // macOS reports ru_maxrss in bytes.
    usage_.peakMemoryBytes = static_cast<std::uint64_t>(usage.ru_maxrss);
#else
    // Linux reports ru_maxrss in kilobytes. This branch keeps local
    // development builds useful; the target project is macOS.
    usage_.peakMemoryBytes =
        static_cast<std::uint64_t>(usage.ru_maxrss) * 1024ULL;
#endif

    usage_.available = true;
}

ResourceUsage ResourceMonitor::getUsage() const {
    return usage_;
}
