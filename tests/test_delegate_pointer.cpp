#include <catch2/catch_test_macros.hpp>
#include <syerror/SyError.hpp>

namespace {
using syerror::ErrorHandlerDelegate;
using syerror::ErrorObj;
using syerror::IError;
using syerror::TypedErrorHandlerDelegate;

struct GeneralHandler final : ErrorHandlerDelegate {
    int calls{};
    IError* last{};
    void invoke(IError& error) override {
        ++calls;
        last = &error;
    }
};

struct IntHandler final : TypedErrorHandlerDelegate<ErrorObj<int>> {
    int calls{};
    mutable int checks{};
    bool allowed{true};
    [[nodiscard]] bool canApply(const ErrorObj<int>&) const override {
        ++checks;
        return allowed;
    }
    void callback(ErrorObj<int>& error) override {
        ++calls;
        ++error.details;
    }
};

struct ReferenceOverride final : TypedErrorHandlerDelegate<ErrorObj<int>> {
    int reference_calls{};
    int callback_calls{};
    void invoke(IError&) override { ++reference_calls; }
    void callback(ErrorObj<int>&) override { ++callback_calls; }
};
} // namespace

TEST_CASE("Base delegate pointer overload ignores null without calling the reference override") {
    GeneralHandler handler;
    ErrorHandlerDelegate& polymorphic = handler;
    polymorphic.invoke(static_cast<IError*>(nullptr));
    REQUIRE(handler.calls == 0);
    REQUIRE(handler.last == nullptr);
}

TEST_CASE("Base delegate pointer overload dispatches nonnull objects through virtual reference invoke") {
    GeneralHandler handler;
    ErrorObj<int> error{17};
    ErrorHandlerDelegate& polymorphic = handler;
    polymorphic.invoke(static_cast<IError*>(&error));
    REQUIRE(handler.calls == 1);
    REQUIRE(handler.last == &error);
}

TEST_CASE("Typed delegate pointer overload ignores null without evaluating predicate") {
    IntHandler handler;
    ErrorHandlerDelegate& polymorphic = handler;
    polymorphic.invoke(static_cast<IError*>(nullptr));
    REQUIRE(handler.calls == 0);
    REQUIRE(handler.checks == 0);
}

TEST_CASE("Typed delegate pointer overload distinguishes mismatched and matching dynamic types") {
    IntHandler handler;
    ErrorObj<int> matching{4};
    ErrorObj<double> other{9.5};
    ErrorHandlerDelegate& polymorphic = handler;
    polymorphic.invoke(static_cast<IError*>(&other));
    REQUIRE(handler.checks == 0);
    REQUIRE(handler.calls == 0);
    polymorphic.invoke(static_cast<IError*>(&matching));
    REQUIRE(handler.checks == 1);
    REQUIRE(handler.calls == 1);
    REQUIRE(matching.details == 5);
}

TEST_CASE("Typed delegate reference overload retains predicate filtering and callback semantics") {
    IntHandler handler;
    ErrorObj<int> matching{4};
    ErrorHandlerDelegate& polymorphic = handler;
    handler.allowed = false;
    polymorphic.invoke(static_cast<IError&>(matching));
    REQUIRE(handler.checks == 1);
    REQUIRE(handler.calls == 0);
    handler.allowed = true;
    polymorphic.invoke(static_cast<IError&>(matching));
    REQUIRE(handler.checks == 2);
    REQUIRE(handler.calls == 1);
    REQUIRE(matching.details == 5);
}

TEST_CASE("Existing reference invoke overrides retain virtual dispatch") {
    ReferenceOverride handler;
    ErrorObj<int> matching{3};
    ErrorHandlerDelegate& polymorphic = handler;
    polymorphic.invoke(static_cast<IError&>(matching));
    REQUIRE(handler.reference_calls == 1);
    REQUIRE(handler.callback_calls == 0);
}

TEST_CASE("Pointer invocation retains a derived delegate reference override") {
    ReferenceOverride handler;
    ErrorObj<int> matching{3};
    ErrorHandlerDelegate& polymorphic = handler;
    polymorphic.invoke(static_cast<IError*>(&matching));
    REQUIRE(handler.reference_calls == 1);
    REQUIRE(handler.callback_calls == 0);
}
