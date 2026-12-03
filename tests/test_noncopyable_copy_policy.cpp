#include <catch2/catch_test_macros.hpp>
#include <syerror/SyError.hpp>
#include "allocation_failure.hpp"
#include "exclusion_copy_fault_sweep.hpp"

#include <memory>
#include <type_traits>

namespace {
struct HandleLike {
    int shared_state{};
    HandleLike() = default;
    HandleLike(const HandleLike&) = delete;
};
struct NoopDelegate final : syerror::ErrorHandlerDelegate {
    void invoke(syerror::IError&) override {}
};
} // namespace

static_assert(!std::is_copy_constructible_v<HandleLike>);
static_assert(std::is_copy_constructible_v<syerror::ErrorObj<HandleLike>>);
static_assert(!std::is_constructible_v<syerror::ErrorObj<HandleLike>, const HandleLike&>);

TEST_CASE("Copying noncopyable and nonclonable details borrows the same live referent") {
    syerror::ErrorObj<HandleLike> owner;
    owner.details.shared_state = 7;
    syerror::ErrorObj<HandleLike> copied{owner};
    auto polymorphic = owner.clone();
    auto* cloned = dynamic_cast<syerror::ErrorObj<HandleLike>*>(polymorphic.get());
    REQUIRE(cloned != nullptr);
    REQUIRE(&copied.details == &owner.details);
    REQUIRE(&cloned->details == &owner.details);
    copied.details.shared_state = 21;
    REQUIRE(owner.details.shared_state == 21);
    REQUIRE(cloned->details.shared_state == 21);
}

TEST_CASE("Borrowed external noncopyable details remain usable after the wrapper ends") {
    HandleLike external;
    external.shared_state = 19;
    std::unique_ptr<syerror::ErrorObj<HandleLike>> copied;
    {
        syerror::ErrorObj<HandleLike> borrowed{external};
        copied = std::make_unique<syerror::ErrorObj<HandleLike>>(borrowed);
    }
    REQUIRE(&copied->details == &external);
    copied->details.shared_state = 38;
    REQUIRE(external.shared_state == 38);
}

TEST_CASE("Copying noncopyable details does not share instance-level exclusions") {
    syerror::ErrorObj<HandleLike> source;
    auto handler = std::make_shared<NoopDelegate>();
    REQUIRE(source.excludeDelegate(handler));
    syerror::ErrorObj<HandleLike> copied{source};
    REQUIRE(copied.includeDelegate(handler));
    REQUIRE_FALSE(copied.includeDelegate(handler));
    REQUIRE(source.includeDelegate(handler));
}

TEST_CASE("Noncopyable default construction propagates allocation failure") {
    bool caught = false;
    {
        syerror_test_faults::ScopedFailure fault{0};
        try { syerror::ErrorObj<HandleLike> unused; (void)unused; }
        catch (const std::bad_alloc&) { caught = true; }
    }
    REQUIRE(caught);
    syerror::ErrorObj<HandleLike> valid;
    REQUIRE(valid.details.shared_state == 0);
}

TEST_CASE("Borrow-only copy and clone remain exception-safe for copied exclusions") {
    syerror::ErrorObj<HandleLike> source;
    auto handler = std::make_shared<NoopDelegate>();
    syerror_test_faults::verify_excluded_copy_and_clone(source, handler);
}
