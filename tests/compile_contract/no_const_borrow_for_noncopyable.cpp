#include <syerror/SyError.hpp>

struct NonCopyable {
    NonCopyable() = default;
    NonCopyable(const NonCopyable&) = delete;
};

// Contract: a const lvalue cannot be borrowed or copied for noncopyable Type.
void invalid_const_borrow() {
    const NonCopyable source{};
    syerror::ErrorObj<NonCopyable> value{source};
}
