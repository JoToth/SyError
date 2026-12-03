#include <syerror/SyError.hpp>

// Contract: a Type without getDelegates() can be wrapped but not dispatched.
void invalid_dispatch() {
    syerror::ErrorObj<int> value{42};
    value.invokeDelegates();
}
