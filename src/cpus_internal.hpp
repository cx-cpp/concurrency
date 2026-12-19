#pragma once
// How many processors this process may use, which in a container is often fewer than the machine has.
#include <algorithm>
#include <cstddef>
#include <fstream>
#include <string>
#include <thread>
#ifdef __linux__
#include <sched.h>
#endif

namespace ieum::concurrency::detail {

// The smallest CPU quota (cpu.max of cgroup v2) of the group and those above it, in whole processors rounded up; 0 if none.
inline std::size_t quota_cpus(const std::string &root, std::string group) {
    std::size_t least = 0;
    while (true) {
        std::ifstream file(root + group + "/cpu.max");
        long long quota = 0, period = 0; // the quota reads "max" where there is none, which fails here
        if (file >> quota >> period && quota > 0 && period > 0) {
            const auto cpus = static_cast<std::size_t>((quota + period - 1) / period);
            least = least ? std::min(least, cpus) : cpus;
        }
        if (group.empty()) return least;
        const auto slash = group.rfind('/');
        group.erase(slash == std::string::npos ? 0 : slash);
    }
}

inline std::size_t usable_cpus() {
    std::size_t cpus = std::max(1u, std::thread::hardware_concurrency());
#ifdef __linux__
    cpu_set_t set;
    if (::sched_getaffinity(0, sizeof set, &set) == 0) cpus = static_cast<std::size_t>(CPU_COUNT(&set)); // taskset, cpuset
    std::ifstream groups("/proc/self/cgroup");
    for (std::string line; std::getline(groups, line);)
        if (line.starts_with("0::"))
            if (const auto quota = quota_cpus("/sys/fs/cgroup", line.substr(3))) cpus = std::min(cpus, quota); // docker --cpus
#endif
    return std::max<std::size_t>(1, cpus);
}

} // namespace ieum::concurrency::detail
