// Custom T::clone() gives deep copies; a noncopyable T without clone() is borrowed.
#include <syerror/SyError.hpp>

#include <iostream>
#include <memory>

struct SnapshotData {
    std::unique_ptr<int> payload;
    explicit SnapshotData(int n) : payload(std::make_unique<int>(n)) {}
    [[nodiscard]] std::unique_ptr<SnapshotData> clone() const {
        return std::make_unique<SnapshotData>(*payload);
    }
};

struct LiveHandle {
    std::unique_ptr<int> counter;
    explicit LiveHandle(int n) : counter(std::make_unique<int>(n)) {}
    LiveHandle(const LiveHandle&) = delete;
    LiveHandle(LiveHandle&&) = default;
};

int main() {
    syerror::ErrorObj<SnapshotData> snapshot{SnapshotData{10}};
    syerror::ErrorObj<SnapshotData> copied{snapshot};
    auto cloned_base = snapshot.clone();
    auto* cloned = dynamic_cast<syerror::ErrorObj<SnapshotData>*>(cloned_base.get());
    if (!cloned || &snapshot.details == &copied.details ||
        &snapshot.details == &cloned->details) return 1;

    *snapshot.details.payload = 20;
    if (*copied.details.payload != 10 || *cloned->details.payload != 10) return 2;

    // Borrow-only copies DO NOT extend the lifetime of the referent.
    // Keep 'live' alive until all wrappers and clones have been destroyed.
    syerror::ErrorObj<LiveHandle> live{LiveHandle{7}};
    syerror::ErrorObj<LiveHandle> borrowed_copy{live};
    std::unique_ptr<syerror::IError> borrowed_clone = live.clone();
    auto* borrowed = dynamic_cast<syerror::ErrorObj<LiveHandle>*>(borrowed_clone.get());
    if (!borrowed || &live.details != &borrowed_copy.details ||
        &live.details != &borrowed->details) return 3;

    *borrowed_copy.details.counter = 8;
    if (*live.details.counter != 8 || *borrowed->details.counter != 8) return 4;
    std::cout << "deep copy=" << *copied.details.payload
              << " shared live handle=" << *live.details.counter << '\n';
}
