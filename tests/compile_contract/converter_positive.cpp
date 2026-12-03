#include <syerror/SyError.hpp>
#include <type_traits>

struct LedgerDetails { int code = 13; };
struct LegacyCode { int value; };
enum class LegacyClass { mismatch, accepted };

namespace syerror {
template<> struct Converter<ErrorObj<LedgerDetails, true>, LegacyCode> {
    static LegacyCode convert(const ErrorObj<LedgerDetails, true>& source) {
        return {source.details.code};
    }
};
template<> struct Converter<ErrorObj<LedgerDetails, false>, LegacyCode> {
    static LegacyCode convert(const ErrorObj<LedgerDetails, false>& source) {
        return {source.details.code};
    }
};
template<> struct Converter<ErrorObj<LedgerDetails, false>, int> {
    static int convert(const ErrorObj<LedgerDetails, false>& source) {
        return source.details.code;
    }
};
template<> struct Converter<ErrorObj<LedgerDetails, true>, LegacyClass> {
    static LegacyClass convert(const ErrorObj<LedgerDetails, true>& source) {
        return source.details.code == 13 ? LegacyClass::accepted : LegacyClass::mismatch;
    }
};
}

static_assert(std::is_convertible_v<syerror::ErrorObj<LedgerDetails, true>, LegacyCode>);
static_assert(!std::is_convertible_v<syerror::ErrorObj<LedgerDetails, false>, LegacyCode>);
static_assert(std::is_convertible_v<syerror::ErrorObj<LedgerDetails, true>, LegacyClass>);
int main() {
    syerror::ErrorObj<LedgerDetails, true> enabled;
    LegacyCode implicit = enabled;
    syerror::ErrorObj<LedgerDetails> disabled;
    LegacyCode explicit_ = syerror::convert<LegacyCode>(disabled);
    const int numeric = syerror::convert<int>(disabled);
    LegacyClass enumeration = enabled;
    return implicit.value == 13 && explicit_.value == 13 && numeric == 13 &&
                   enumeration == LegacyClass::accepted ? 0 : 1;
}
