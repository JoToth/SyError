#include <syerror/SyError.hpp>
struct Unmapped {};
void forbidden() {
    syerror::ErrorObj<int, true> source{42};
    auto unmapped = syerror::convert<Unmapped>(source); // no legacy specialization
    (void)unmapped;
}
