#include <syerror/SyError.hpp>

#include <cstdlib>
#include <functional>
#include <iostream>
#include <memory>
#include <type_traits>
#include <utility>

using namespace syerror;

// Deliberately keep runtime checks enabled in Release builds as well.
[[noreturn]] void fail(const char* condition) {
    std::cerr << "SyError consumer contract failed: " << condition << '\n';
    std::exit(EXIT_FAILURE);
}
#define CHECK(condition) do { if (!(condition)) fail(#condition); } while (false)


struct Details {
    const int code;
    int events = 0;
    explicit Details(int code) : code(code) {}
    static DelegateList& getDelegates() { static DelegateList delegates; return delegates; }
};

struct Callback final : TypedErrorHandlerDelegate<ErrorObj<Details>> {
    int calls = 0;
    void callback(ErrorObj<Details>& error) override {
        ++calls;
        ++error.details.events;
    }
};

struct SimpleHandler final : ErrorHandlerDelegate {
    int calls = 0;
    void invoke(IError&) override { ++calls; }
};

struct BorrowOnly {
    int value{};
    BorrowOnly() = default;
    BorrowOnly(const BorrowOnly&) = delete;
};

// A downstream library supplies these mappings; SyError does not own them.
struct LegacyCode { int code; const void* source; };
namespace syerror {
template<> struct Converter<ErrorObj<Details, false>, LegacyCode> {
    static LegacyCode convert(const ErrorObj<Details, false>& source) {
        return {source.details.code, &source};
    }
};
template<> struct Converter<ErrorObj<Details, true>, LegacyCode> {
    static LegacyCode convert(const ErrorObj<Details, true>& source) {
        return {source.details.code, &source};
    }
};
} // namespace syerror
static_assert(!std::is_convertible_v<ErrorObj<Details>, LegacyCode>);
static_assert(std::is_convertible_v<ErrorObj<Details, true>, LegacyCode>);
static_assert(!std::is_convertible_v<ErrorObj<int, true>, LegacyCode>);

static_assert(std::is_abstract_v<IError>);
static_assert(std::is_base_of_v<IError, ErrorObj<int>>);
static_assert(!std::is_convertible_v<int, ErrorObj<int>>);
static_assert(!std::is_copy_assignable_v<ErrorObj<int>>);
static_assert(!std::is_move_assignable_v<ErrorObj<int>>);
static_assert(!std::is_constructible_v<ErrorObj<BorrowOnly>, const BorrowOnly&>);
static_assert(!IClonable<int>);
static_assert(std::is_same_v<decltype((std::declval<const ErrorObj<Details>&>().details)), Details&>);

int main() {
    ErrorObj<Details> explicit_conversion{60};
    const LegacyCode explicit_legacy = syerror::convert<LegacyCode>(explicit_conversion);
    CHECK(explicit_legacy.code == 60 && explicit_legacy.source == &explicit_conversion);
    ErrorObj<Details, true> implicit_conversion{61};
    const LegacyCode implicit_legacy = implicit_conversion;
    CHECK(implicit_legacy.code == 61 && implicit_legacy.source == &implicit_conversion);

    ErrorObj<int> integer{42};
    const auto erased = integer.clone();
    const auto* cloned = dynamic_cast<const ErrorObj<int>*>(erased.get());
    CHECK(cloned && cloned->details == 42 && &cloned->details != &integer.details);

    BorrowOnly external{};
    external.value = 7;
    ErrorObj<BorrowOnly> borrowed{external};
    const auto borrowed_clone = borrowed.clone();
    const auto* borrowed_copy = dynamic_cast<const ErrorObj<BorrowOnly>*>(borrowed_clone.get());
    CHECK(borrowed_copy && &borrowed_copy->details == &external);

    Details external_details{17};
    ErrorObj<Details> borrowed_details{external_details};
    CHECK(&borrowed_details.details == &external_details);
    ErrorObj<Details> wrapped_details{std::ref(external_details)};
    CHECK(&wrapped_details.details == &external_details);
    const Details immutable_details{29};
    ErrorObj<Details> owned_from_const{immutable_details};
    CHECK(owned_from_const.details.code == 29 && &owned_from_const.details != &immutable_details);

    auto handler = std::make_shared<Callback>();
    auto& delegates = Details::getDelegates();
    CHECK(delegates.add(handler));
    ErrorObj<Details> item{31};
    item.invokeDelegates();
    CHECK(handler->calls == 1 && item.details.events == 1);
    CHECK(item.excludeDelegate(handler));
    item.invokeDelegates();
    CHECK(handler->calls == 1);
    CHECK(item.includeDelegate(handler));
    item.invokeDelegates();
    CHECK(handler->calls == 2);
    CHECK(delegates.remove(handler));

    SimpleHandler generic;
    ErrorHandlerDelegate& polymorphic = generic;
    polymorphic.invoke(static_cast<IError*>(nullptr));
    CHECK(generic.calls == 0);
    polymorphic.invoke(integer);
    CHECK(generic.calls == 1);
    return 0;
}
