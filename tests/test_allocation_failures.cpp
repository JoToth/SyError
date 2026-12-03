#include <catch2/catch_test_macros.hpp>
#include <syerror/SyError.hpp>
#include "allocation_failure.hpp"

#include <cstddef>
#include <cstdlib>
#include <memory>
#include <new>
#include <utility>

// The exclusion lookup/erase path contains no allocating operations or
// user-provided throwing comparators. Its noexcept guarantee prevents
// accidental introduction of unexpected exception paths.
using SyErrorHandler = syerror::DelegateList::Handler;
static_assert(noexcept(std::declval<syerror::detail::Exclusions&>().include(
    std::declval<const SyErrorHandler&>())));
static_assert(noexcept(std::declval<const syerror::detail::Exclusions&>().contains(
    std::declval<const SyErrorHandler&>())));

// Deliberate, test-only global allocation fault injection.
// This source is linked into syerror_tests (not the SyError library).
// Never run assertions or Catch2 machinery with an armed fault: only the
// operation under test is allowed to consume the failure.
namespace syerror_test_faults {
thread_local int allocations_before_failure = -1;
thread_local unsigned allocation_attempts = 0;
int arm_after(int successful_allocations) noexcept {
    const int previous = allocations_before_failure;
    allocations_before_failure = successful_allocations;
    allocation_attempts = 0;
    return previous;
}
void restore(int previous) noexcept { allocations_before_failure = previous; }
unsigned attempts() noexcept { return allocation_attempts; }
} // namespace syerror_test_faults

namespace {
struct NoopHandler final : syerror::ErrorHandlerDelegate {
    void invoke(syerror::IError&) override {}
};
} // namespace

void* operator new(std::size_t size) {
    if (syerror_test_faults::allocations_before_failure >= 0) {
        ++syerror_test_faults::allocation_attempts;
        if (syerror_test_faults::allocations_before_failure-- == 0) {
            syerror_test_faults::allocations_before_failure = -1;
            throw std::bad_alloc{};
        }
    }
    if (void* result = std::malloc(size == 0 ? 1 : size)) return result;
    throw std::bad_alloc{};
}
void* operator new[](std::size_t size) { return ::operator new(size); }
void operator delete(void* pointer) noexcept { std::free(pointer); }
void operator delete[](void* pointer) noexcept { std::free(pointer); }
void operator delete(void* pointer, std::size_t) noexcept { std::free(pointer); }
void operator delete[](void* pointer, std::size_t) noexcept { std::free(pointer); }

TEST_CASE("Delegate registration preserves the list if allocation fails") {
    syerror::DelegateList list;
    auto handler = std::make_shared<NoopHandler>();
    bool caught = false;
    unsigned attempts = 0;
    {
        syerror_test_faults::ScopedFailure fault{0};
        try { (void)list.add(handler); }
        catch (const std::bad_alloc&) { caught = true; }
        attempts = syerror_test_faults::attempts();
    }
    REQUIRE(caught);
    REQUIRE(attempts == 1);
    REQUIRE(list.snapshot().empty());
    REQUIRE(list.add(handler));
    REQUIRE(list.remove(handler));
}

TEST_CASE("A failed snapshot copy preserves registered delegates") {
    syerror::DelegateList list;
    auto handler = std::make_shared<NoopHandler>();
    REQUIRE(list.add(handler));
    bool caught = false;
    unsigned attempts = 0;
    {
        syerror_test_faults::ScopedFailure fault{0};
        try { (void)list.snapshot(); }
        catch (const std::bad_alloc&) { caught = true; }
        attempts = syerror_test_faults::attempts();
    }
    REQUIRE(caught);
    REQUIRE(attempts == 1);
    REQUIRE(list.snapshot().size() == 1);
    REQUIRE(list.remove(handler));
}

TEST_CASE("Delegate exclusion propagates map and hash allocation errors without false exclusions") {
    auto handler = std::make_shared<NoopHandler>();
    for (int successful_allocations : {0, 1}) {
        syerror::ErrorObj<int> value{42};
        bool caught = false;
        unsigned attempts = 0;
        {
            syerror_test_faults::ScopedFailure fault{successful_allocations};
            try { (void)value.excludeDelegate(handler); }
            catch (const std::bad_alloc&) { caught = true; }
            attempts = syerror_test_faults::attempts();
        }
        REQUIRE(caught);
        REQUIRE(attempts == static_cast<unsigned>(successful_allocations + 1));
        REQUIRE_FALSE(value.includeDelegate(handler));
        REQUIRE(value.excludeDelegate(handler));
        REQUIRE(value.includeDelegate(handler));
    }
}

TEST_CASE("Copy construction propagates allocation failure and leaves original value unchanged") {
    syerror::ErrorObj<int> source{21};
    bool caught = false;
    {
        syerror_test_faults::ScopedFailure fault{0};
        try { syerror::ErrorObj<int> copy{source}; (void)copy; }
        catch (const std::bad_alloc&) { caught = true; }
    }
    REQUIRE(caught);
    REQUIRE(source.details == 21);
    syerror::ErrorObj<int> copied{source};
    REQUIRE(&copied.details != &source.details);
    REQUIRE(copied.details == 21);
}

TEST_CASE("Polymorphic clone propagates outer and inner allocation failures") {
    syerror::ErrorObj<int> source{37};
    for (int successful_allocations : {0, 1}) {
        bool caught = false;
        unsigned attempts = 0;
        {
            syerror_test_faults::ScopedFailure fault{successful_allocations};
            try { (void)source.clone(); }
            catch (const std::bad_alloc&) { caught = true; }
            attempts = syerror_test_faults::attempts();
        }
        REQUIRE(caught);
        REQUIRE(attempts == static_cast<unsigned>(successful_allocations + 1));
        REQUIRE(source.details == 37);
    }
    auto cloned = source.clone();
    auto* typed = dynamic_cast<syerror::ErrorObj<int>*>(cloned.get());
    REQUIRE(typed != nullptr);
    REQUIRE(typed->details == 37);
    REQUIRE(&typed->details != &source.details);
}

TEST_CASE("Cloning an excluded error is exception-safe at every allocation stage") {
    syerror::ErrorObj<int> source{97};
    auto handler = std::make_shared<NoopHandler>();
    REQUIRE(source.excludeDelegate(handler));

    int failed_stages = 0;
    bool completed = false;
    for (int stage = 0; stage < 16; ++stage) {
        std::unique_ptr<syerror::IError> result;
        bool allocation_failed = false;
        {
            syerror_test_faults::ScopedFailure fault{stage};
            try { result = source.clone(); }
            catch (const std::bad_alloc&) { allocation_failed = true; }
        }
        // Every failure leaves the original exclusion list unchanged.
        REQUIRE(source.includeDelegate(handler));
        REQUIRE(source.excludeDelegate(handler));
        REQUIRE(source.details == 97);
        if (allocation_failed) {
            ++failed_stages;
        } else {
            REQUIRE(result != nullptr);
            auto* typed = dynamic_cast<syerror::ErrorObj<int>*>(result.get());
            REQUIRE(typed != nullptr);
            REQUIRE(&typed->details != &source.details);
            REQUIRE(typed->details == 97);
            REQUIRE(typed->includeDelegate(handler));
            REQUIRE_FALSE(typed->includeDelegate(handler));
            REQUIRE(source.includeDelegate(handler));
            REQUIRE(source.excludeDelegate(handler));
            completed = true;
            break;
        }
    }
    REQUIRE(failed_stages >= 3);  // outer, details, and exclusion allocations
    REQUIRE(completed);
}
