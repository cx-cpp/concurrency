#include <ieum/concurrency.hpp>
#include "../src/cpus_internal.hpp"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#define CHECK(condition) do { if (!(condition)) { std::fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition); std::exit(1); } } while (0)

namespace concurrency = ieum::concurrency;

// The quota files are read from a folder that stands for /sys/fs/cgroup.
void test_quota() {
    namespace fs = std::filesystem;
    using concurrency::detail::quota_cpus;
    const fs::path root = fs::temp_directory_path() / ("concurrency-cgroup-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root / "a" / "b");
    const auto put = [&](const fs::path &folder, const char *text) { std::ofstream(root / folder / "cpu.max") << text; };
    CHECK(quota_cpus(root.string(), "/a/b") == 0); // no files
    put("a/b", "max 100000\n");
    CHECK(quota_cpus(root.string(), "/a/b") == 0);
    put("a/b", "250000 100000\n");
    CHECK(quota_cpus(root.string(), "/a/b") == 3); // two and a half processors
    put("a", "50000 100000\n");
    CHECK(quota_cpus(root.string(), "/a/b") == 1); // the group above allows less
    put("", "800000 100000\n");
    CHECK(quota_cpus(root.string(), "") == 8 && quota_cpus(root.string(), "/") == 8); // what a container sees
    fs::remove_all(root);
}

void test_affinity() {
#ifdef __linux__
    cpu_set_t all, one;
    CHECK(::sched_getaffinity(0, sizeof all, &all) == 0);
    CPU_ZERO(&one);
    for (int i = 0; i < CPU_SETSIZE; ++i)
        if (CPU_ISSET(i, &all)) { CPU_SET(i, &one); break; }
    CHECK(::sched_setaffinity(0, sizeof one, &one) == 0);
    CHECK(concurrency::Pool().size() == 1);
    CHECK(::sched_setaffinity(0, sizeof all, &all) == 0);
#endif
}

int main() {
    test_quota();
    test_affinity();
    CHECK(concurrency::Pool().size() >= 1);
    {
        const concurrency::Pool pool(3);
        CHECK(pool.size() == 3);
        std::vector<std::future<int>> results;
        for (int i = 0; i < 1000; ++i) results.push_back(pool.submit([i] { return i * 2; }));
        for (int i = 0; i < 1000; ++i) CHECK(results[static_cast<std::size_t>(i)].get() == i * 2);
        CHECK(pool.submit([text = std::make_unique<std::string>("moved")] { return *text; }).get() == "moved");
        bool threw = false;
        try { pool.submit([]() -> int { throw std::runtime_error("boom"); }).get(); } catch (const std::runtime_error &) { threw = true; }
        CHECK(threw);
        pool.post([] { throw std::runtime_error("printed and dropped"); });
        CHECK(pool.submit([] { return 1; }).get() == 1);
    }
    std::atomic<int> done{0};
    {
        const concurrency::Pool pool(2);
        for (int i = 0; i < 100; ++i) pool.post([&done, pool] { // a job may hold the pool and post more
            pool.post([&done] { ++done; });
            ++done;
        });
    }
    for (int i = 0; i < 500 && done != 200; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10)); // the last copy may live in a job
    CHECK(done == 200);
    std::puts("all concurrency tests passed");
}
