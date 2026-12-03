// Concurrent readers dispatch their OWN errors; registry mutation occurs between rounds.
// No single ErrorObj's exclusion state is accessed concurrently.
#include <syerror/SyError.hpp>

#include <atomic>
#include <barrier>
#include <iostream>
#include <memory>
#include <thread>
#include <vector>

struct WorkEvent {
    int task_id;
    static syerror::DelegateList& getDelegates() {
        static syerror::DelegateList delegates;
        return delegates;
    }
};
using WorkError = syerror::ErrorObj<WorkEvent>;

struct Metrics final : syerror::TypedErrorHandlerDelegate<WorkError> {
    std::atomic<int> events{0};
    void callback(WorkError&) override {
        events.fetch_add(1, std::memory_order_relaxed);
    }
};

int main() {
    constexpr int worker_count = 4;
    constexpr int calls_per_round = 100;
    auto metrics = std::make_shared<Metrics>();
    auto& registry = WorkEvent::getDelegates();
    if (!registry.add(metrics)) return 1;

    std::barrier phase_boundary{worker_count + 1};
    std::vector<std::thread> workers;
    workers.reserve(worker_count);
    for (int id = 0; id < worker_count; ++id) {
        workers.emplace_back([id, &phase_boundary]() {
            for (int n = 0; n < calls_per_round; ++n) {
                WorkError error{WorkEvent{id * calls_per_round + n}};
                error.invokeDelegates();
            }
            phase_boundary.arrive_and_wait(); // Main thread changes the registry.
            phase_boundary.arrive_and_wait();
            for (int n = 0; n < calls_per_round; ++n) {
                WorkError error{WorkEvent{id * calls_per_round + n}};
                error.invokeDelegates(); // Empty registry now.
            }
        });
    }

    phase_boundary.arrive_and_wait();
    const bool removed = registry.remove(metrics);
    phase_boundary.arrive_and_wait();
    for (auto& worker : workers) worker.join();

    const int observed = metrics->events.load(std::memory_order_relaxed);
    std::cout << "observed=" << observed << " expected="
              << worker_count * calls_per_round << '\n';
    return removed && observed == worker_count * calls_per_round ? 0 : 2;
}
