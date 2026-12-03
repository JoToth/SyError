#include <syerror/SyError.hpp>
struct LegacyValue { int code; };
namespace syerror {
template<> struct Converter<ErrorObj<int, false>, LegacyValue> {
    static LegacyValue convert(const ErrorObj<int, false>& value) { return {value.details}; }
};
}
void forbidden() {
    syerror::ErrorObj<int> source{42};
    LegacyValue implicit = source; // the specialization alone must NOT enable implicit conversion
    (void)implicit;
}
