#include <cx/concurrency.hpp>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <stdexcept>
#include <thread>
#include <vector>

#define CHECK(condition) do { if (!(condition)) { std::fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition); std::exit(1); } } while (0)

namespace concurrency = cx::concurrency;
using namespace std::chrono_literals;

void test_order_and_close() {
    const concurrency::Channel<int> channel(2);
    CHECK(!channel.try_pop());
    CHECK(channel.try_push(1));
    CHECK(channel.push(2));
    CHECK(!channel.try_push(3)); // full
    channel.close();
    channel.close();
    CHECK(!channel.push(4));
    CHECK(!channel.try_push(4));
    CHECK(channel.pop() == 1); // what was inside is still delivered
    CHECK(channel.try_pop() == 2);
    CHECK(!channel.pop());
    CHECK(!channel.try_pop());
    bool threw = false;
    try { concurrency::Channel<int> empty(0); } catch (const std::invalid_argument &) { threw = true; }
    CHECK(threw);
}

void test_move_only() {
    const concurrency::Channel<std::unique_ptr<int>> channel(1);
    CHECK(channel.push(std::make_unique<int>(7)));
    CHECK(**channel.pop() == 7);
}

// A push waits for space and a pop waits for a value; close wakes both.
void test_waiting() {
    const concurrency::Channel<int> channel(1);
    CHECK(channel.push(1));
    std::atomic<bool> pushed{false};
    std::thread producer([channel, &pushed] { pushed = channel.push(2); });
    std::this_thread::sleep_for(20ms);
    CHECK(!pushed);
    CHECK(channel.pop() == 1);
    producer.join();
    CHECK(pushed);

    std::atomic<bool> accepted{true};
    std::thread blocked([channel, &accepted] { accepted = channel.push(3); }); // full
    std::this_thread::sleep_for(20ms);
    channel.close();
    blocked.join();
    CHECK(!accepted);

    const concurrency::Channel<int> empty(1);
    std::atomic<bool> ended{false};
    std::thread consumer([empty, &ended] { ended = !empty.pop(); });
    std::this_thread::sleep_for(20ms);
    empty.close();
    consumer.join();
    CHECK(ended);
}

void test_many_threads() {
    const concurrency::Channel<int> channel(8);
    std::atomic<long> sum{0}, count{0};
    std::vector<std::thread> producers, consumers;
    for (int c = 0; c < 4; ++c) consumers.emplace_back([channel, &sum, &count] {
        while (auto value = channel.pop()) { sum += *value; ++count; }
    });
    for (int p = 0; p < 4; ++p) producers.emplace_back([channel] {
        for (int i = 1; i <= 5000; ++i) CHECK(channel.push(i));
    });
    for (auto &thread : producers) thread.join();
    channel.close();
    for (auto &thread : consumers) thread.join();
    CHECK(count == 20000);
    CHECK(sum == 4L * 5000 * 5001 / 2);
}

int main() {
    test_order_and_close();
    test_move_only();
    test_waiting();
    test_many_threads();
    std::puts("all channel tests passed");
}
