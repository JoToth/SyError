#include <syerror/SyError.hpp>
#include <cassert>
int main() {
    syerror::ErrorObj<int> result{42};
    assert(result.details == 42);
}
