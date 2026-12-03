#include <syerror/SyError.hpp>

// Contract: constructing a result from a scalar is explicit by default.
syerror::ErrorObj<int> invalid_copy_initialization = 42;
