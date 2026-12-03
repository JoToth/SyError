// Standalone illustration. This file is not part of the production library.
#include <syerror/SyError.hpp>

struct Details { int http_code; };
struct LegacyStatus { int legacy_code; };

// A legacy integration provides this specialization, NOT SyError.
namespace syerror {
template<> struct Converter<ErrorObj<Details, true>, LegacyStatus> {
    static LegacyStatus convert(const ErrorObj<Details, true>& source) {
        return {source.details.http_code};
    }
};
}

int main() {
    syerror::ErrorObj<Details, true> result{Details{503}};
    LegacyStatus status = result;
    LegacyStatus explicitly_converted = syerror::convert<LegacyStatus>(result);
    return status.legacy_code == 503 && explicitly_converted.legacy_code == 503 ? 0 : 1;
}
