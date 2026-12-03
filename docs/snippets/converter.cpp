#include <syerror/SyError.hpp>

#include <type_traits>

struct HttpStatus { int code; };
struct OldStatus { int value; };

namespace syerror {
template<>
struct Converter<ErrorObj<HttpStatus>, OldStatus> {
    static OldStatus convert(const ErrorObj<HttpStatus>& source) {
        return {source.details.code};
    }
};

template<>
struct Converter<ErrorObj<HttpStatus, true>, OldStatus> {
    static OldStatus convert(const ErrorObj<HttpStatus, true>& source) {
        return {source.details.code};
    }
};
} // namespace syerror

static_assert(!std::is_convertible_v<syerror::ErrorObj<HttpStatus>, OldStatus>);
static_assert(std::is_convertible_v<syerror::ErrorObj<HttpStatus, true>, OldStatus>);

int main() {
    syerror::ErrorObj<HttpStatus> modern{HttpStatus{503}};
    OldStatus explicit_legacy = syerror::convert<OldStatus>(modern);
    syerror::ErrorObj<HttpStatus, true> enabled{HttpStatus{429}};
    OldStatus implicit_legacy = enabled;
    return explicit_legacy.value == 503 && implicit_legacy.value == 429 ? 0 : 1;
}
