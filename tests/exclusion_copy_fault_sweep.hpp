#pragma once

#include <catch2/catch_test_macros.hpp>
#include <syerror/SyError.hpp>
#include "allocation_failure.hpp"

#include <memory>
#include <new>

namespace syerror_test_faults {
template<class T>
void verify_default_allocation_failure() {
    bool caught = false;
    {
        ScopedFailure fault{0};
        try { syerror::ErrorObj<T> unused; (void)unused; }
        catch (const std::bad_alloc&) { caught = true; }
    }
    REQUIRE(caught);
    syerror::ErrorObj<T> valid;
    (void)valid;
}

// Walk the sequence of allocations used by copying and polymorphic cloning
// an error with an actual exclusion. The list/map/set partially constructed
// during failure must not change the source or leak a false exclusion.
// This helper operates on already-instantiated production detail types.
template<class T, bool AllowImplicitConversion = false>
void verify_excluded_copy_and_clone(syerror::ErrorObj<T, AllowImplicitConversion>& source,
                                    const syerror::DelegateList::Handler& handler) {
    REQUIRE(source.excludeDelegate(handler));
    const T* original_details = &source.details;
    int copy_failures = 0;
    int clone_failures = 0;
    bool copy_completed = false;
    bool clone_completed = false;

    for (int stage = 0; stage < 16; ++stage) {
        bool allocation_failed = false;
        bool copied_exclusion_was_present = false;
        {
            ScopedFailure fault{stage};
            try {
                syerror::ErrorObj<T, AllowImplicitConversion> copy{source};
                copied_exclusion_was_present = copy.includeDelegate(handler);
            } catch (const std::bad_alloc&) {
                allocation_failed = true;
            }
        }
        REQUIRE(&source.details == original_details);
        REQUIRE(source.includeDelegate(handler));
        REQUIRE(source.excludeDelegate(handler));
        if (allocation_failed) {
            ++copy_failures;
        } else {
            REQUIRE(copied_exclusion_was_present);
            copy_completed = true;
            break;
        }
    }

    for (int stage = 0; stage < 16; ++stage) {
        bool allocation_failed = false;
        std::unique_ptr<syerror::IError> erased;
        {
            ScopedFailure fault{stage};
            try { erased = source.clone(); }
            catch (const std::bad_alloc&) { allocation_failed = true; }
        }
        REQUIRE(&source.details == original_details);
        REQUIRE(source.includeDelegate(handler));
        REQUIRE(source.excludeDelegate(handler));
        if (allocation_failed) {
            ++clone_failures;
        } else {
            REQUIRE(erased != nullptr);
            auto* typed = dynamic_cast<syerror::ErrorObj<T, AllowImplicitConversion>*>(erased.get());
            REQUIRE(typed != nullptr);
            REQUIRE(typed->includeDelegate(handler));
            clone_completed = true;
            break;
        }
    }
    REQUIRE(copy_failures >= 1);
    REQUIRE(clone_failures >= 1);
    REQUIRE(copy_completed);
    REQUIRE(clone_completed);
}
} // namespace syerror_test_faults
