#include <syerror/SyError.hpp>
struct Target { int code; };
namespace syerror {
template<> struct Converter<ErrorObj<int, true>, Target> {
    static Target convert(const int& code) { return {code}; } // details-only is not this API
};
}
void forbidden() {
    syerror::ErrorObj<int, true> source{42};
    auto result = syerror::convert<Target>(source);
    (void)result;
}
