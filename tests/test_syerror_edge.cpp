#include <catch2/catch_test_macros.hpp>
#include <syerror/SyError.hpp>
#include "allocation_failure.hpp"

#include "exclusion_copy_fault_sweep.hpp"
#include <atomic>
#include <cstddef>
#include <functional>
#include <latch>
#include <memory>
#include <new>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace {
using syerror::DelegateList;
using syerror::ErrorHandlerDelegate;
using syerror::ErrorObj;
using syerror::IError;

struct Callback final : ErrorHandlerDelegate {
    explicit Callback(std::function<void(IError&)> body) : body(std::move(body)) {}
    void invoke(IError& error) override { body(error); }
    std::function<void(IError&)> body;
};

struct HasDelegates {
    int value{};
    static DelegateList& getDelegates() { static DelegateList list; return list; }
};

struct ClonePreferred {
    int value{};
    bool return_null{false};
    inline static int copies = 0;
    inline static int clones = 0;
    ClonePreferred() = default;
    ClonePreferred(const ClonePreferred& other) : value(other.value) { ++copies; }
    std::unique_ptr<ClonePreferred> clone() const {
        ++clones;
        if (return_null) return {};
        auto result = std::make_unique<ClonePreferred>();
        result->value = value;
        return result;
    }
};

struct UniqueDetails {
    int value{};
    UniqueDetails() = default;
    UniqueDetails(const UniqueDetails&) = delete;
};
} // namespace

TEST_CASE("Cloning prefers a Type clone over the copy constructor") {
    ClonePreferred::copies = 0;
    ClonePreferred::clones = 0;
    ErrorObj<ClonePreferred> original;
    original.details.value = 21;

    auto polymorphic = original.clone();
    const auto* copy = dynamic_cast<const ErrorObj<ClonePreferred>*>(polymorphic.get());
    REQUIRE(copy != nullptr);
    REQUIRE(&copy->details != &original.details);
    REQUIRE(copy->details.value == 21);
    REQUIRE(ClonePreferred::clones == 1);
    REQUIRE(ClonePreferred::copies == 0);
}

TEST_CASE("Copy construction and polymorphic clone share the Type clone priority") {
    ClonePreferred::copies = 0;
    ClonePreferred::clones = 0;
    ErrorObj<ClonePreferred> source;
    source.details.value = 42;

    ErrorObj<ClonePreferred> copied{source};
    auto erased = source.clone();
    auto* cloned = dynamic_cast<ErrorObj<ClonePreferred>*>(erased.get());

    REQUIRE(cloned != nullptr);
    REQUIRE(&copied.details != &source.details);
    REQUIRE(&cloned->details != &source.details);
    REQUIRE(&copied.details != &cloned->details);
    REQUIRE(copied.details.value == 42);
    REQUIRE(cloned->details.value == 42);
    REQUIRE(ClonePreferred::clones == 2);
    REQUIRE(ClonePreferred::copies == 0);
}

TEST_CASE("A copyable Type clone can switch from borrowed fallback to owned copy") {
    ClonePreferred::copies = 0;
    ClonePreferred::clones = 0;
    ErrorObj<ClonePreferred> source;
    source.details.value = 83;
    source.details.return_null = true;
    auto fallback = source.clone();
    auto* borrowed = dynamic_cast<ErrorObj<ClonePreferred>*>(fallback.get());
    REQUIRE(borrowed != nullptr);
    REQUIRE(&borrowed->details == &source.details);
    REQUIRE(borrowed->details.value == 83);

    source.details.return_null = false;
    auto result = source.clone();
    auto* owned = dynamic_cast<ErrorObj<ClonePreferred>*>(result.get());
    REQUIRE(owned != nullptr);
    REQUIRE(&owned->details != &source.details);
    REQUIRE(owned->details.value == 83);
    REQUIRE(ClonePreferred::copies == 0);
    REQUIRE(ClonePreferred::clones == 2);
}

TEST_CASE("Cloning borrowed copyable details creates independent owned details") {
    int external = 14;
    ErrorObj<int> borrowed{external};
    auto polymorphic = borrowed.clone();
    auto* cloned = dynamic_cast<ErrorObj<int>*>(polymorphic.get());
    REQUIRE(cloned != nullptr);
    REQUIRE(&cloned->details != &external);
    cloned->details = 88;
    REQUIRE(external == 14);
}

TEST_CASE("Noncopyable clone fallback shares changes with the original details") {
    ErrorObj<UniqueDetails> original;
    original.details.value = 6;
    auto polymorphic = original.clone();
    auto* clone = dynamic_cast<ErrorObj<UniqueDetails>*>(polymorphic.get());
    REQUIRE(clone != nullptr);
    REQUIRE(&clone->details == &original.details);
    clone->details.value = 17;
    REQUIRE(original.details.value == 17);
}

TEST_CASE("Moving borrowed details keeps the original external referent") {
    int external = 7;
    ErrorObj<int> borrowed{external};
    ErrorObj<int> moved{std::move(borrowed)};
    REQUIRE(&moved.details == &external);
    moved.details = 25;
    REQUIRE(external == 25);
}

TEST_CASE("Moving an error transfers its exclusions without retaining a delegate") {
    auto& list = HasDelegates::getDelegates();
    int invocations = 0;
    auto handler = std::make_shared<Callback>([&](IError&) { ++invocations; });
    REQUIRE(list.add(handler));
    ErrorObj<HasDelegates> source;
    REQUIRE(source.excludeDelegate(handler));

    ErrorObj<HasDelegates> destination{std::move(source)};
    destination.invokeDelegates();
    REQUIRE(invocations == 0);
    REQUIRE(destination.includeDelegate(handler));
    destination.invokeDelegates();
    REQUIRE(invocations == 1);
    REQUIRE(list.remove(handler));
}

TEST_CASE("Cloned exclusions are independent from the source") {
    auto& list = HasDelegates::getDelegates();
    int invocations = 0;
    auto handler = std::make_shared<Callback>([&](IError&) { ++invocations; });
    REQUIRE(list.add(handler));
    ErrorObj<HasDelegates> original;
    REQUIRE(original.excludeDelegate(handler));

    auto polymorphic = original.clone();
    auto* clone = dynamic_cast<ErrorObj<HasDelegates>*>(polymorphic.get());
    REQUIRE(clone != nullptr);
    REQUIRE(clone->includeDelegate(handler));
    original.invokeDelegates();
    REQUIRE(invocations == 0);
    clone->invokeDelegates();
    REQUIRE(invocations == 1);
    REQUIRE(original.includeDelegate(handler));
    REQUIRE_FALSE(clone->includeDelegate(handler));
    REQUIRE(list.remove(handler));
}

TEST_CASE("Null delegates are rejected without changing registry or exclusions") {
    DelegateList list;
    DelegateList::Handler absent;
    REQUIRE_FALSE(list.add(absent));
    REQUIRE_FALSE(list.remove(absent));
    REQUIRE(list.snapshot().empty());
    ErrorObj<int> error{4};
    REQUIRE_FALSE(error.excludeDelegate(absent));
    REQUIRE_FALSE(error.includeDelegate(absent));
}

TEST_CASE("A newly created delegate at an excluded object's former address is not excluded") {
    alignas(Callback) std::byte storage[sizeof(Callback)];
    auto construct = [&](std::function<void(IError&)> fn) -> std::shared_ptr<Callback> {
        auto* raw = new (storage) Callback(std::move(fn));
        return {raw, [](Callback* ptr) { ptr->~Callback(); }};
    };
    ErrorObj<HasDelegates> error;
    auto& list = HasDelegates::getDelegates();
    int invocations = 0;
    void* original_address = nullptr;
    {
        auto old_handler = construct([](IError&) {});
        original_address = old_handler.get();
        REQUIRE(error.excludeDelegate(old_handler));
    }
    auto new_handler = construct([&](IError&) { ++invocations; });
    REQUIRE(new_handler.get() == original_address);
    REQUIRE(list.add(new_handler));
    error.invokeDelegates();
    REQUIRE(invocations == 1);
    REQUIRE_FALSE(error.includeDelegate(new_handler));
    REQUIRE(list.remove(new_handler));
}

TEST_CASE("Concurrent list edits affect the next snapshot, not an active invocation") {
    auto& list = HasDelegates::getDelegates();
    std::latch entered(1);
    std::latch release(1);
    std::vector<int> calls;
    auto first = std::make_shared<Callback>([&](IError&) {
        calls.push_back(1);
        entered.count_down();
        release.wait();
    });
    auto removed = std::make_shared<Callback>([&](IError&) { calls.push_back(2); });
    auto added = std::make_shared<Callback>([&](IError&) { calls.push_back(3); });
    REQUIRE(list.add(first));
    REQUIRE(list.add(removed));
    ErrorObj<HasDelegates> error;

    std::thread dispatcher([&] { error.invokeDelegates(); });
    entered.wait();
    const bool removed_success = list.remove(removed);
    const bool added_success = list.add(added);
    release.count_down();
    dispatcher.join();

    REQUIRE(removed_success);
    REQUIRE(added_success);
    REQUIRE(calls == std::vector<int>{1, 2});
    REQUIRE(list.remove(first));
    calls.clear();
    error.invokeDelegates();
    REQUIRE(calls == std::vector<int>{3});
    REQUIRE(list.remove(added));
}

TEST_CASE("A snapshot retains a removed delegate until its callback completes") {
    auto& list = HasDelegates::getDelegates();
    std::latch entered(1);
    std::latch release(1);
    auto first = std::make_shared<Callback>([&](IError&) {
        entered.count_down();
        release.wait();
    });
    int invocations = 0;
    auto second = std::make_shared<Callback>([&](IError&) { ++invocations; });
    std::weak_ptr<Callback> weak = second;
    REQUIRE(list.add(first));
    REQUIRE(list.add(second));
    ErrorObj<HasDelegates> error;

    std::thread dispatcher([&] { error.invokeDelegates(); });
    entered.wait();
    const bool removed_success = list.remove(second);
    second.reset();
    const bool alive_during_snapshot = !weak.expired();
    release.count_down();
    dispatcher.join();

    REQUIRE(removed_success);
    REQUIRE(alive_during_snapshot);
    REQUIRE(invocations == 1);
    REQUIRE(weak.expired());
    REQUIRE(list.remove(first));
}

TEST_CASE("Aliased delegates sharing ownership are excluded by delegate object identity") {
    struct Pair {
        int first_calls{};
        int second_calls{};
        Callback first{[this](IError&) { ++first_calls; }};
        Callback second{[this](IError&) { ++second_calls; }};
    };
    auto pair = std::make_shared<Pair>();
    std::shared_ptr<ErrorHandlerDelegate> first(pair, &pair->first);
    std::shared_ptr<ErrorHandlerDelegate> second(pair, &pair->second);
    auto& list = HasDelegates::getDelegates();
    REQUIRE(list.add(first));
    REQUIRE(list.add(second));

    ErrorObj<HasDelegates> error;
    REQUIRE(error.excludeDelegate(first));
    error.invokeDelegates();
    REQUIRE(pair->first_calls == 0);
    REQUIRE(pair->second_calls == 1);

    REQUIRE(list.remove(first));
    REQUIRE(list.remove(second));
}

TEST_CASE("Cloning propagates failures from details copy without changing the source") {
    struct ThrowingCopy {
        int value{};
        bool throw_on_copy{true};
        ThrowingCopy() = default;
        ThrowingCopy(const ThrowingCopy& source)
            : value(source.value), throw_on_copy(source.throw_on_copy) {
            if (throw_on_copy) throw std::runtime_error("copy failed");
        }
    };
    ErrorObj<ThrowingCopy> original;
    original.details.value = 12;
    REQUIRE_THROWS_AS(original.clone(), std::runtime_error);
    REQUIRE_THROWS_AS((ErrorObj<ThrowingCopy>{original}), std::runtime_error);
    REQUIRE(original.details.value == 12);

    original.details.throw_on_copy = false;
    ErrorObj<ThrowingCopy> copied{original};
    REQUIRE(copied.details.value == 12);
    auto cloned = original.clone();
    auto* typed = dynamic_cast<ErrorObj<ThrowingCopy>*>(cloned.get());
    REQUIRE(typed != nullptr);
    REQUIRE(typed->details.value == 12);
    syerror_test_faults::verify_default_allocation_failure<ThrowingCopy>();
    auto handler = std::make_shared<Callback>([](IError&) {});
    syerror_test_faults::verify_excluded_copy_and_clone(original, handler);
}

TEST_CASE("Cloning propagates failures from a custom Type clone") {
    struct ThrowingClone {
        int value{};
        bool throw_on_clone{true};
        bool return_null{false};
        ThrowingClone() = default;
        std::unique_ptr<ThrowingClone> clone() const {
            if (throw_on_clone) throw std::runtime_error("clone failed");
            if (return_null) return {};
            return std::make_unique<ThrowingClone>(*this);
        }
    };
    ErrorObj<ThrowingClone> original;
    original.details.value = 5;
    REQUIRE_THROWS_AS(original.clone(), std::runtime_error);
    REQUIRE(original.details.value == 5);

    original.details.throw_on_clone = false;
    auto cloned = original.clone();
    auto* typed = dynamic_cast<ErrorObj<ThrowingClone>*>(cloned.get());
    REQUIRE(typed != nullptr);
    REQUIRE(typed->details.value == 5);

    original.details.return_null = true;
    auto fallback = original.clone();
    auto* borrowed = dynamic_cast<ErrorObj<ThrowingClone>*>(fallback.get());
    REQUIRE(borrowed != nullptr);
    REQUIRE(&borrowed->details == &original.details);
    original.details.return_null = false;
    syerror_test_faults::verify_default_allocation_failure<ThrowingClone>();
    auto handler = std::make_shared<Callback>([](IError&) {});
    syerror_test_faults::verify_excluded_copy_and_clone(original, handler);
}

TEST_CASE("Constructors propagate details construction errors without taking ownership") {
    // Switchable fixtures exercise both outcomes of the same template instantiation.
    // An always-throwing fixture would make its success path inherently unreachable.
    static bool should_throw_default = true;
    struct ThrowingDefault {
        ThrowingDefault() {
            if (should_throw_default) throw std::runtime_error("default failed");
        }
    };
    struct ThrowingArgument {
        int value{};
        explicit ThrowingArgument(int input) : value(input) {
            if (input < 0) throw std::runtime_error("argument failed");
        }
    };
    struct ThrowingConstCopy {
        bool throw_on_copy{true};
        ThrowingConstCopy() = default;
        ThrowingConstCopy(const ThrowingConstCopy& source)
            : throw_on_copy(source.throw_on_copy) {
            if (throw_on_copy) throw std::runtime_error("copy failed");
        }
    };
    const ThrowingConstCopy source;
    REQUIRE_THROWS_AS((ErrorObj<ThrowingDefault>{}), std::runtime_error);
    REQUIRE_THROWS_AS((ErrorObj<ThrowingArgument>{-5}), std::runtime_error);
    REQUIRE_THROWS_AS((ErrorObj<ThrowingConstCopy>{source}), std::runtime_error);

    should_throw_default = false;
    ErrorObj<ThrowingDefault> default_constructed;
    (void)default_constructed;
    ErrorObj<ThrowingArgument> argument_constructed{5};
    (void)argument_constructed;
    ThrowingConstCopy copyable_source;
    copyable_source.throw_on_copy = false;
    ErrorObj<ThrowingConstCopy> copy_constructed{std::as_const(copyable_source)};
    REQUIRE_FALSE(copy_constructed.details.throw_on_copy);
    // A type used to verify a failing constructor must also exercise the
    // successful copy/clone path of that same ErrorObj<Type> instantiation.
    auto default_copy = ErrorObj<ThrowingDefault>{default_constructed};
    REQUIRE(&default_copy.details != &default_constructed.details);
    auto default_clone = default_constructed.clone();
    auto* default_clone_typed = dynamic_cast<ErrorObj<ThrowingDefault>*>(default_clone.get());
    REQUIRE(default_clone_typed != nullptr);
    REQUIRE(&default_clone_typed->details != &default_constructed.details);

    ErrorObj<ThrowingArgument> argument_copy{argument_constructed};
    REQUIRE(argument_copy.details.value == 5);
    REQUIRE(&argument_copy.details != &argument_constructed.details);
    auto argument_clone = argument_constructed.clone();
    auto* argument_clone_typed = dynamic_cast<ErrorObj<ThrowingArgument>*>(argument_clone.get());
    REQUIRE(argument_clone_typed != nullptr);
    REQUIRE(argument_clone_typed->details.value == 5);
    REQUIRE(&argument_clone_typed->details != &argument_constructed.details);

    ErrorObj<ThrowingConstCopy> copy_of_copy{copy_constructed};
    REQUIRE_FALSE(copy_of_copy.details.throw_on_copy);
    REQUIRE(&copy_of_copy.details != &copy_constructed.details);
    auto successful_clone = copy_constructed.clone();
    auto* successful_typed = dynamic_cast<ErrorObj<ThrowingConstCopy>*>(successful_clone.get());
    REQUIRE(successful_typed != nullptr);
    REQUIRE_FALSE(successful_typed->details.throw_on_copy);
    REQUIRE(&successful_typed->details != &copy_constructed.details);

    // The failed path is still required on the same instantiated type.
    copy_constructed.details.throw_on_copy = true;
    REQUIRE_THROWS_AS(copy_constructed.clone(), std::runtime_error);
    copy_constructed.details.throw_on_copy = false;
    syerror_test_faults::verify_default_allocation_failure<ThrowingDefault>();
    auto handler = std::make_shared<Callback>([](IError&) {});
    syerror_test_faults::verify_excluded_copy_and_clone(default_constructed, handler);
    syerror_test_faults::verify_excluded_copy_and_clone(argument_constructed, handler);
    syerror_test_faults::verify_excluded_copy_and_clone(copy_constructed, handler);
    should_throw_default = true;
}

TEST_CASE("A null custom clone result preserves the existing non-owning fallback") {
    struct NullClone {
        int value{7};
        bool return_null{true};
        std::unique_ptr<NullClone> clone() const {
            if (return_null) return {};
            return std::make_unique<NullClone>(*this);
        }
    };
    ErrorObj<NullClone> source;
    auto polymorphic = source.clone();
    auto* cloned = dynamic_cast<ErrorObj<NullClone>*>(polymorphic.get());
    REQUIRE(cloned != nullptr);
    REQUIRE(&cloned->details == &source.details);
    cloned->details.value = 19;
    REQUIRE(source.details.value == 19);

    source.details.return_null = false;
    auto owned_clone = source.clone();
    auto* owned = dynamic_cast<ErrorObj<NullClone>*>(owned_clone.get());
    REQUIRE(owned != nullptr);
    REQUIRE(&owned->details != &source.details);
    REQUIRE(owned->details.value == 19);
    syerror_test_faults::verify_default_allocation_failure<NullClone>();
    auto handler = std::make_shared<Callback>([](IError&) {});
    syerror_test_faults::verify_excluded_copy_and_clone(source, handler);
}

TEST_CASE("A custom clone can alternate between owned and borrowed results") {
    struct MaybeClone {
        bool return_null{};
        int value{7};
        std::unique_ptr<MaybeClone> clone() const {
            if (return_null) return {};
            return std::make_unique<MaybeClone>(*this);
        }
    };
    ErrorObj<MaybeClone> source;
    auto owned_clone = source.clone();
    auto* owned = dynamic_cast<ErrorObj<MaybeClone>*>(owned_clone.get());
    REQUIRE(owned != nullptr);
    REQUIRE(&owned->details != &source.details);
    source.details.return_null = true;
    auto borrowed_clone = source.clone();
    auto* borrowed = dynamic_cast<ErrorObj<MaybeClone>*>(borrowed_clone.get());
    REQUIRE(borrowed != nullptr);
    REQUIRE(&borrowed->details == &source.details);
    source.details.return_null = false;
    syerror_test_faults::verify_default_allocation_failure<MaybeClone>();
    auto handler = std::make_shared<Callback>([](IError&) {});
    syerror_test_faults::verify_excluded_copy_and_clone(source, handler);
}

TEST_CASE("A delegate-bearing details type preserves callbacks after failed snapshot allocation") {
    auto& list = HasDelegates::getDelegates();
    int calls{};
    auto handler = std::make_shared<Callback>([&](IError&) { ++calls; });
    REQUIRE(list.add(handler));
    ErrorObj<HasDelegates> error;
    bool caught = false;
    {
        syerror_test_faults::ScopedFailure fault{0};
        try { error.invokeDelegates(); }
        catch (const std::bad_alloc&) { caught = true; }
    }
    REQUIRE(caught);
    REQUIRE(calls == 0);
    error.invokeDelegates();
    REQUIRE(calls == 1);
    REQUIRE(list.remove(handler));
}

TEST_CASE("A copyable Type clone failure preserves the source and still permits successful copying") {
    ErrorObj<ClonePreferred> source;
    source.details.value = 123;
    for (int failure_stage : {0, 1}) {
        bool caught = false;
        unsigned attempts = 0;
        {
            syerror_test_faults::ScopedFailure fault{failure_stage};
            try { (void)source.clone(); }
            catch (const std::bad_alloc&) { caught = true; }
            attempts = syerror_test_faults::attempts();
        }
        REQUIRE(caught);
        REQUIRE(attempts == static_cast<unsigned>(failure_stage + 1));
        REQUIRE(source.details.value == 123);
    }
    auto owned = source.clone();
    auto* cloned = dynamic_cast<ErrorObj<ClonePreferred>*>(owned.get());
    REQUIRE(cloned != nullptr);
    REQUIRE(&cloned->details != &source.details);
    REQUIRE(cloned->details.value == 123);
}

TEST_CASE("Existing default-initializable details types recover after allocation failure") {
    auto verify_default = []<class T>() {
        bool caught = false;
        {
            syerror_test_faults::ScopedFailure fault{0};
            try { ErrorObj<T> unused; (void)unused; }
            catch (const std::bad_alloc&) { caught = true; }
        }
        REQUIRE(caught);
        ErrorObj<T> valid;
        (void)valid;
    };
    verify_default.template operator()<HasDelegates>();
    verify_default.template operator()<ClonePreferred>();
    verify_default.template operator()<UniqueDetails>();
}

TEST_CASE("Copying and cloning exclusions preserve owner identity even when allocation fails") {
    auto handler = std::make_shared<Callback>([](IError&) {});
    ErrorObj<HasDelegates> with_delegates;
    ErrorObj<ClonePreferred> clone_preferred;
    ErrorObj<UniqueDetails> noncopyable;
    syerror_test_faults::verify_excluded_copy_and_clone(with_delegates, handler);
    syerror_test_faults::verify_excluded_copy_and_clone(clone_preferred, handler);
    syerror_test_faults::verify_excluded_copy_and_clone(noncopyable, handler);
}

TEST_CASE("A delegate callback exception unwinds the snapshot without corrupting its list") {
    auto& list = HasDelegates::getDelegates();
    int calls = 0;
    auto throwing = std::make_shared<Callback>([&](IError&) {
        ++calls;
        throw std::runtime_error("intentional callback failure");
    });
    REQUIRE(list.add(throwing));
    ErrorObj<HasDelegates> error;
    REQUIRE_THROWS_AS(error.invokeDelegates(), std::runtime_error);
    REQUIRE(calls == 1);
    REQUIRE(list.remove(throwing));
    error.invokeDelegates();
    REQUIRE(calls == 1);
}
