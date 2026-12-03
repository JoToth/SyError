#include <catch2/catch_test_macros.hpp>
#include <syerror/SyError.hpp>
#include "allocation_failure.hpp"
#include "exclusion_copy_fault_sweep.hpp"

#include <stdexcept>
#include <type_traits>

namespace {
struct ReceiptDetails {
    int code{};
};
struct LegacyReceipt {
    int code{};
    const void* source{};
};
struct LegacyNumeric {
    int code{};
};
} // namespace

// The legacy integration owns these specializations. No SyError default
// converter is ever provided. Both signatures receive the whole result.
namespace syerror {
template<> struct Converter<ErrorObj<ReceiptDetails, false>, LegacyReceipt> {
    static LegacyReceipt convert(const ErrorObj<ReceiptDetails, false>& result) {
        return {result.details.code, &result};
    }
};
template<> struct Converter<ErrorObj<ReceiptDetails, true>, LegacyReceipt> {
    static LegacyReceipt convert(const ErrorObj<ReceiptDetails, true>& result) {
        return {result.details.code, &result};
    }
};
template<> struct Converter<ErrorObj<ReceiptDetails, false>, LegacyNumeric> {
    static LegacyNumeric convert(const ErrorObj<ReceiptDetails, false>& result) {
        if (result.details.code == -1) throw std::runtime_error("legacy mapping failed");
        return {result.details.code};
    }
};
template<> struct Converter<ErrorObj<ReceiptDetails, true>, LegacyNumeric> {
    static LegacyNumeric convert(const ErrorObj<ReceiptDetails, true>& result) {
        if (result.details.code == -1) throw std::runtime_error("legacy mapping failed");
        return {result.details.code};
    }
};
} // namespace syerror

using ExplicitReceipt = syerror::ErrorObj<ReceiptDetails, false>;
using ImplicitReceipt = syerror::ErrorObj<ReceiptDetails, true>;
static_assert(syerror::detail::HasConverter<ExplicitReceipt, LegacyReceipt>);
static_assert(syerror::detail::HasConverter<ImplicitReceipt, LegacyReceipt>);
static_assert(!syerror::detail::HasConverter<syerror::ErrorObj<int>, LegacyReceipt>);
static_assert(!std::is_convertible_v<ExplicitReceipt, LegacyReceipt>);
static_assert(std::is_convertible_v<ImplicitReceipt, LegacyReceipt>);
static_assert(!std::is_convertible_v<ImplicitReceipt, int>);

TEST_CASE("Explicit legacy converter reads the full ErrorObj without implicit opt-in") {
    ExplicitReceipt result{ReceiptDetails{27}};
    const ExplicitReceipt& constant = result;
    auto converted = syerror::convert<LegacyReceipt>(constant);
    REQUIRE(converted.code == 27);
    REQUIRE(converted.source == &result);
}

TEST_CASE("Implicit legacy conversion requires opt-in and a matching specialization") {
    ImplicitReceipt result{ReceiptDetails{41}};
    LegacyReceipt converted = result;
    REQUIRE(converted.code == 41);
    REQUIRE(converted.source == &result);

    auto explicit_ = syerror::convert<LegacyReceipt>(result);
    REQUIRE(explicit_.code == 41);
    REQUIRE(explicit_.source == &result);
}

TEST_CASE("Legacy converter exceptions are propagated by both entry points") {
    ExplicitReceipt explicit_result{ReceiptDetails{7}};
    auto normal = syerror::convert<LegacyNumeric>(explicit_result);
    REQUIRE(normal.code == 7);
    explicit_result.details.code = -1;
    REQUIRE_THROWS_AS(syerror::convert<LegacyNumeric>(explicit_result), std::runtime_error);

    ImplicitReceipt implicit_result{ReceiptDetails{8}};
    LegacyNumeric implicit = implicit_result;
    REQUIRE(implicit.code == 8);
    implicit_result.details.code = -1;
    REQUIRE_THROWS_AS(static_cast<LegacyNumeric>(implicit_result), std::runtime_error);
}

namespace {
struct HarmlessLegacyHandler final : syerror::ErrorHandlerDelegate {
    void invoke(syerror::IError&) override {}
};
}

TEST_CASE("Both converter opt-in modes preserve copy and clone exception safety") {
    const auto handler = std::make_shared<HarmlessLegacyHandler>();
    ExplicitReceipt explicit_result{ReceiptDetails{19}};
    ImplicitReceipt implicit_result{ReceiptDetails{20}};
    syerror_test_faults::verify_excluded_copy_and_clone(explicit_result, handler);
    syerror_test_faults::verify_excluded_copy_and_clone(implicit_result, handler);
}

TEST_CASE("Both converter modes forward owned construction allocation failures") {
    bool caught_explicit = false;
    bool caught_implicit = false;
    {
        syerror_test_faults::ScopedFailure fault{0};
        try { ExplicitReceipt value{ReceiptDetails{17}}; (void)value; }
        catch (const std::bad_alloc&) { caught_explicit = true; }
    }
    {
        syerror_test_faults::ScopedFailure fault{0};
        try { ImplicitReceipt value{ReceiptDetails{18}}; (void)value; }
        catch (const std::bad_alloc&) { caught_implicit = true; }
    }
    REQUIRE(caught_explicit);
    REQUIRE(caught_implicit);
}
