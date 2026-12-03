// Callbacks may register/remove handlers and recursively dispatch events.
// An existing snapshot remains stable; a nested/new dispatch sees the new list.
#include <syerror/SyError.hpp>

#include <iostream>
#include <memory>
#include <string>
#include <utility>

struct JobEvent {
    std::string name;
    static syerror::DelegateList& getDelegates() {
        static syerror::DelegateList delegates;
        return delegates;
    }
};
using JobError = syerror::ErrorObj<JobEvent>;

struct Observer final : syerror::TypedErrorHandlerDelegate<JobError> {
    int received{};
    void callback(JobError&) override { ++received; }
};

struct RotateObserver final : syerror::TypedErrorHandlerDelegate<JobError> {
    explicit RotateObserver(std::shared_ptr<Observer> successor)
        : successor(std::move(successor)) {}

    std::shared_ptr<Observer> successor;
    std::weak_ptr<syerror::ErrorHandlerDelegate> self;
    int received{};
    bool reconfigured{};

    void callback(JobError&) override {
        ++received;
        auto& list = JobEvent::getDelegates();
        const bool added = list.add(successor);
        const bool removed = list.remove(self.lock());
        reconfigured = added && removed;

        // The dispatcher does not hold the registry lock while calling us.
        JobError nested{JobEvent{"nested event"}};
        nested.invokeDelegates(); // Only successor sees the nested event.
    }
};

int main() {
    auto observer = std::make_shared<Observer>();
    auto rotating = std::make_shared<RotateObserver>(observer);
    rotating->self = rotating;
    auto& list = JobEvent::getDelegates();
    if (!list.add(rotating)) return 1;

    JobError event{JobEvent{"first event"}};
    event.invokeDelegates();
    // The newly added observer sees the nested event but not the outer snapshot.
    if (rotating->received != 1 || observer->received != 1 || !rotating->reconfigured)
        return 2;

    event.invokeDelegates(); // Only successor remains registered.
    const bool success = rotating->received == 1 && observer->received == 2;
    if (!list.remove(observer)) return 3;
    std::cout << "rotating=" << rotating->received
              << " successor=" << observer->received << '\n';
    return success ? 0 : 4;
}
