// Adapt a modern SyError to a legacy service response without coupling the library.
#include <syerror/SyError.hpp>

#include <iostream>
#include <string>
#include <type_traits>

struct HttpProblem {
    int status;
    std::string operation;
};

struct LegacyError {
    int error_code;
    std::string description;
};

namespace application {
template<bool Implicit>
LegacyError map(const syerror::ErrorObj<HttpProblem, Implicit>& source) {
    const auto& d = source.details;
    return {d.status, "legacy: " + d.operation};
}
} // namespace application

// Specializations belong to the legacy integration layer, not SyError.
namespace syerror {
template<>
struct Converter<ErrorObj<HttpProblem>, LegacyError> {
    static LegacyError convert(const ErrorObj<HttpProblem>& source) {
        return application::map(source);
    }
};
template<>
struct Converter<ErrorObj<HttpProblem, true>, LegacyError> {
    static LegacyError convert(const ErrorObj<HttpProblem, true>& source) {
        return application::map(source);
    }
};
} // namespace syerror

static_assert(!std::is_convertible_v<syerror::ErrorObj<HttpProblem>, LegacyError>);
static_assert(std::is_convertible_v<syerror::ErrorObj<HttpProblem, true>, LegacyError>);

int main() {
    // The default mode allows explicit conversion only.
    syerror::ErrorObj<HttpProblem> modern{HttpProblem{409, "create-order"}};
    LegacyError explicit_legacy = syerror::convert<LegacyError>(modern);

    // Opt-in mode allows an implicit bridge for older APIs.
    syerror::ErrorObj<HttpProblem, true> enabled{HttpProblem{503, "bill-order"}};
    LegacyError implicit_legacy = enabled;

    if (explicit_legacy.error_code != 409 ||
        explicit_legacy.description != "legacy: create-order" ||
        implicit_legacy.error_code != 503 ||
        implicit_legacy.description != "legacy: bill-order") return 1;

    std::cout << explicit_legacy.description << " (" << explicit_legacy.error_code << ")\n"
              << implicit_legacy.description << " (" << implicit_legacy.error_code << ")\n";
}
