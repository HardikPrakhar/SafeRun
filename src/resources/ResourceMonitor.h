#ifndef SAFERUN_RESOURCE_MONITOR_H
#define SAFERUN_RESOURCE_MONITOR_H

#include <cstdint>
#include <sys/resource.h>

struct ResourceUsage {
    double wallTimeMs = 0.0;
    double cpuTimeMs = 0.0;
    std::uint64_t peakMemoryBytes = 0;
    bool available = false;
};

class ResourceMonitor {
public:
    void record(const rusage& usage);
    ResourceUsage getUsage() const;

private:
    ResourceUsage usage_;
};

#endif
