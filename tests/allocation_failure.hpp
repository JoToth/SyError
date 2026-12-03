#pragma once

namespace syerror_test_faults {
// Allocation fault injection is deliberately test-only. State is thread-local;
// an armed failure affects only the next allocations on the calling thread.
int arm_after(int successful_allocations) noexcept;
void restore(int previous) noexcept;
unsigned attempts() noexcept;

class ScopedFailure {
public:
    explicit ScopedFailure(int successful_allocations) noexcept
        : previous_(arm_after(successful_allocations)) {}
    ~ScopedFailure() { restore(previous_); }
    ScopedFailure(const ScopedFailure&) = delete;
    ScopedFailure& operator=(const ScopedFailure&) = delete;
private:
    int previous_;
};
} // namespace syerror_test_faults
