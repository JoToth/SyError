#include <catch2/catch_test_macros.hpp>
#include <syerror/SyError.hpp>
#include "allocation_failure.hpp"
#include <memory>
#include "exclusion_copy_fault_sweep.hpp"
#include <functional>
#include <vector>
#include <stdexcept>
#include <thread>
#include <atomic>
#include <type_traits>

using namespace syerror;

struct Data {
    const int code;
    explicit Data(int code) : code(code) {}
};

struct NonCopy {
    int count{};
    NonCopy() = default;
    NonCopy(const NonCopy&) = delete;
};

struct Cloneable {
    int count{};
    bool return_null{false};
    Cloneable() = default;
    Cloneable(const Cloneable&) = delete;
    std::unique_ptr<Cloneable> clone() const {
        if (return_null) return {};
        auto p = std::make_unique<Cloneable>(); p->count = count; return p;
    }
};

struct DispatchData {
    int x{};
    static DelegateList& getDelegates() { static DelegateList list; return list; }
};

struct Handler : ErrorHandlerDelegate {
    explicit Handler(std::function<void(IError&)> fn) : fn(std::move(fn)) {}
    void invoke(IError& e) override { fn(e); }
    std::function<void(IError&)> fn;
};

struct TypedHandler : TypedErrorHandlerDelegate<ErrorObj<DispatchData>> {
    int calls{};
    bool canApply(const ErrorObj<DispatchData>& e) const override { return e.details.x == 3; }
    void callback(ErrorObj<DispatchData>& e) override { ++calls; ++e.details.x; }
};

TEST_CASE("Owned value supports const fields and nondefault construction") {
    ErrorObj<Data> error{42};
    REQUIRE(error.details.code == 42);
    ErrorObj<int> integer{23};
    REQUIRE(integer.details == 23);
}

TEST_CASE("Copying and cloning immutable-field details preserves independent ownership") {
    ErrorObj<Data> source{42};
    const ErrorObj<Data>& immutable_source = source;
    ErrorObj<Data> copy{immutable_source};
    auto erased = immutable_source.clone();
    auto* clone = dynamic_cast<ErrorObj<Data>*>(erased.get());

    REQUIRE(clone != nullptr);
    REQUIRE(&copy.details != &source.details);
    REQUIRE(&clone->details != &source.details);
    REQUIRE(&clone->details != &copy.details);
    REQUIRE(copy.details.code == 42);
    REQUIRE(clone->details.code == 42);
}

TEST_CASE("Floating point ErrorObj copy and clone preserve values without sharing storage") {
    ErrorObj<double> source{2.5};
    ErrorObj<double> copy{source};
    auto erased = source.clone();
    auto* clone = dynamic_cast<ErrorObj<double>*>(erased.get());

    REQUIRE(clone != nullptr);
    REQUIRE(&copy.details != &source.details);
    REQUIRE(&clone->details != &source.details);
    REQUIRE(copy.details == 2.5);
    REQUIRE(clone->details == 2.5);
    copy.details = 1.0;
    REQUIRE(source.details == 2.5);
}

TEST_CASE("Lvalue and reference_wrapper borrow, const lvalue copies") {
    Data data{7};
    ErrorObj<Data> borrowed{data};
    ErrorObj<Data> wrapped{std::ref(data)};
    const Data frozen{9};
    ErrorObj<Data> copied{frozen};
    REQUIRE(&borrowed.details == &data);
    REQUIRE(&wrapped.details == &data);
    REQUIRE(&copied.details != &frozen);
    REQUIRE(copied.details.code == 9);
}

TEST_CASE("Owned copy and clone independently duplicate details") {
    ErrorObj<int> original{42};
    auto copy = original;
    auto clone = original.clone();
    auto* cloned = dynamic_cast<ErrorObj<int>*>(clone.get());
    REQUIRE(cloned != nullptr);
    REQUIRE(&copy.details != &original.details);
    REQUIRE(&cloned->details != &original.details);
    copy.details = 20;
    REQUIRE(original.details == 42);
}

TEST_CASE("Clone honors IClonable ahead of copy and borrows noncopyable fallback") {
    ErrorObj<Cloneable> first;
    first.details.count = 5;
    auto cloned = first.clone();
    auto* typed = dynamic_cast<ErrorObj<Cloneable>*>(cloned.get());
    REQUIRE(typed != nullptr);
    REQUIRE(&typed->details != &first.details);
    REQUIRE(typed->details.count == 5);
    ErrorObj<NonCopy> second;
    auto fallback = second.clone();
    auto* fallbackTyped = dynamic_cast<ErrorObj<NonCopy>*>(fallback.get());
    REQUIRE(fallbackTyped != nullptr);
    REQUIRE(&fallbackTyped->details == &second.details);
}

TEST_CASE("A noncopyable Type clone can return null then return owned details") {
    ErrorObj<Cloneable> source;
    source.details.count = 61;
    source.details.return_null = true;
    auto borrowed = source.clone();
    const auto* fallback = dynamic_cast<const ErrorObj<Cloneable>*>(borrowed.get());
    REQUIRE(fallback != nullptr);
    REQUIRE(&fallback->details == &source.details);
    REQUIRE(fallback->details.count == 61);

    source.details.return_null = false;
    auto owned = source.clone();
    const auto* duplicate = dynamic_cast<const ErrorObj<Cloneable>*>(owned.get());
    REQUIRE(duplicate != nullptr);
    REQUIRE(&duplicate->details != &source.details);
    REQUIRE(duplicate->details.count == 61);
}

TEST_CASE("Move preserves reference to owned details") {
    ErrorObj<int> original{19};
    int* addr = &original.details;
    ErrorObj<int> moved{std::move(original)};
    REQUIRE(&moved.details == addr);
    REQUIRE(moved.details == 19);
}

TEST_CASE("Delegate registration is idempotent and ordered") {
    DelegateList list;
    std::vector<int> order;
    auto a = std::make_shared<Handler>([&](IError&) { order.push_back(1); });
    auto b = std::make_shared<Handler>([&](IError&) { order.push_back(2); });
    REQUIRE(list.add(a));
    REQUIRE_FALSE(list.add(a));
    REQUIRE(list.add(b));
    REQUIRE(list.remove(a));
    REQUIRE_FALSE(list.remove(a));
    REQUIRE(list.add(a));
    ErrorObj<int> value{1};
    for (auto& h : list.snapshot()) h->invoke(value);
    REQUIRE(order == std::vector<int>{2,1});
}

TEST_CASE("Typed delegates filter by type and predicate") {
    TypedHandler h;
    ErrorObj<int> other{2};
    h.invoke(other);
    ErrorObj<DispatchData> current{DispatchData{2}};
    h.invoke(current);
    REQUIRE(h.calls == 0);
    current.details.x = 3;
    h.invoke(current);
    REQUIRE(h.calls == 1);
    REQUIRE(current.details.x == 4);
}

TEST_CASE("Cloning delegate-bearing details does not dispatch automatically") {
    auto& list = DispatchData::getDelegates();
    int calls{};
    auto handler = std::make_shared<Handler>([&](IError&) { ++calls; });
    REQUIRE(list.add(handler));

    ErrorObj<DispatchData> original{DispatchData{9}};
    auto erased = original.clone();
    auto* clone = dynamic_cast<ErrorObj<DispatchData>*>(erased.get());
    REQUIRE(clone != nullptr);
    REQUIRE(&clone->details != &original.details);
    REQUIRE(clone->details.x == 9);
    REQUIRE(calls == 0);

    clone->invokeDelegates();
    REQUIRE(calls == 1);
    REQUIRE(list.remove(handler));
}

TEST_CASE("Live exclusion, snapshot, and exclusion copying") {
    auto& list = DispatchData::getDelegates();
    std::vector<int> calls;
    auto b = std::make_shared<Handler>([&](IError&) { calls.push_back(2); });
    auto c = std::make_shared<Handler>([&](IError&) { calls.push_back(3); });
    ErrorObj<DispatchData> error{DispatchData{0}};
    auto a = std::make_shared<Handler>([&](IError&) {
        calls.push_back(1);
        (void) error.excludeDelegate(b);
        (void) list.remove(c);
    });
    REQUIRE(list.add(a)); REQUIRE(list.add(b)); REQUIRE(list.add(c));
    error.invokeDelegates();
    REQUIRE(calls == std::vector<int>{1,3});
    auto copy = error;
    REQUIRE(copy.includeDelegate(b));
    REQUIRE_FALSE(error.includeDelegate(c));
    calls.clear();
    copy.invokeDelegates();
    REQUIRE(calls == std::vector<int>{1,2}); // a callback edits original only; b remains enabled in copy
    REQUIRE(list.remove(a)); REQUIRE(list.remove(b));
}

TEST_CASE("Exceptions propagate, callbacks run without list lock") {
    auto& list = DispatchData::getDelegates();
    auto throwing = std::make_shared<Handler>([](IError&) { throw std::runtime_error("test"); });
    REQUIRE(list.add(throwing));
    ErrorObj<DispatchData> error{DispatchData{0}};
    REQUIRE_THROWS_AS(error.invokeDelegates(), std::runtime_error);
    REQUIRE(list.remove(throwing));
}

TEST_CASE("Exclusion does not own delegate and is based on object plus owner identity") {
    ErrorObj<int> error{1};
    std::weak_ptr<ErrorHandlerDelegate> weak;
    {
        auto delegate = std::make_shared<Handler>([](IError&) {});
        weak = delegate;
        REQUIRE(error.excludeDelegate(delegate));
        REQUIRE_FALSE(error.excludeDelegate(delegate));
        REQUIRE(error.includeDelegate(delegate));
        REQUIRE(error.excludeDelegate(delegate));
    }
    REQUIRE(weak.expired());
    auto fresh = std::make_shared<Handler>([](IError&) {});
    REQUIRE_FALSE(error.includeDelegate(fresh));
}

TEST_CASE("Recursive invocation obtains a fresh snapshot") {
    auto& list = DispatchData::getDelegates();
    int count = 0;
    auto handler = std::make_shared<Handler>([&](IError& error) {
        ++count;
        if (count == 1) dynamic_cast<ErrorObj<DispatchData>&>(error).invokeDelegates();
    });
    REQUIRE(list.add(handler));
    ErrorObj<DispatchData> e{DispatchData{1}};
    e.invokeDelegates();
    REQUIRE(count == 2);
    REQUIRE(list.remove(handler));
}

TEST_CASE("Concurrent registration and snapshots are synchronized") {
    DelegateList list;
    std::atomic<int> snaps{0};
    auto h = std::make_shared<Handler>([](IError&) {});
    std::thread writer([&] { for (int i=0; i<1000; ++i) { (void)list.add(h); (void)list.remove(h); } });
    std::thread reader([&] { for (int i=0; i<1000; ++i) { auto s = list.snapshot(); ++snaps; } });
    writer.join(); reader.join();
    REQUIRE(snaps == 1000);
}

TEST_CASE("Aliased shared ownership does not confuse distinct delegate instances") {
    struct Pair { Handler first{[](IError&) {}}; Handler second{[](IError&) {}}; };
    auto both = std::make_shared<Pair>();
    std::shared_ptr<ErrorHandlerDelegate> a(both, &both->first);
    std::shared_ptr<ErrorHandlerDelegate> b(both, &both->second);
    ErrorObj<int> error{12};
    REQUIRE(error.excludeDelegate(a));
    REQUIRE(error.excludeDelegate(b));
    REQUIRE(error.includeDelegate(a));
    REQUIRE(error.includeDelegate(b));
    REQUIRE_FALSE(error.includeDelegate(b));
    DelegateList list;
    REQUIRE(list.add(a));
    REQUIRE(list.add(b));
    REQUIRE(list.snapshot().size() == 2);
}

TEST_CASE("An exclusion survives removal and re-registration of the same delegate") {
    auto& list = DispatchData::getDelegates();
    int called = 0;
    auto h = std::make_shared<Handler>([&](IError&) { ++called; });
    ErrorObj<DispatchData> error{DispatchData{4}};
    REQUIRE(error.excludeDelegate(h));
    REQUIRE(list.add(h));
    error.invokeDelegates();
    REQUIRE(list.remove(h));
    REQUIRE(list.add(h));
    error.invokeDelegates();
    REQUIRE(called == 0);
    REQUIRE(error.includeDelegate(h));
    error.invokeDelegates();
    REQUIRE(called == 1);
    REQUIRE(list.remove(h));
}

TEST_CASE("Copied exclusion state is independent") {
    ErrorObj<int> original{1};
    auto h = std::make_shared<Handler>([](IError&) {});
    REQUIRE(original.excludeDelegate(h));
    auto copy = original;
    REQUIRE(copy.includeDelegate(h));
    REQUIRE_FALSE(copy.includeDelegate(h));
    REQUIRE(original.includeDelegate(h));
}

TEST_CASE("Noncloneable noncopyable copy uses borrowed fallback") {
    ErrorObj<NonCopy> original;
    ErrorObj<NonCopy> copy{original};
    REQUIRE(&copy.details == &original.details);
}

// The default predicate is an actual public behavior: type matches are allowed.
struct DefaultPredicateHandler final : TypedErrorHandlerDelegate<ErrorObj<DispatchData>> {
    int calls{};
    void callback(ErrorObj<DispatchData>&) override { ++calls; }
};

TEST_CASE("Typed delegate default canApply accepts matching error types") {
    DefaultPredicateHandler handler;
    ErrorObj<int> unrelated{1};
    ErrorObj<DispatchData> matching{DispatchData{0}};
    handler.invoke(unrelated);
    REQUIRE(handler.calls == 0);
    handler.invoke(matching);
    REQUIRE(handler.calls == 1);
    handler.invoke(matching);
    REQUIRE(handler.calls == 2);
}

TEST_CASE("Typed DispatchData pointer invocation handles null, mismatched type and predicate") {
    TypedHandler handler;
    ErrorHandlerDelegate& polymorphic = handler;
    ErrorObj<int> other{7};
    ErrorObj<DispatchData> matching{DispatchData{2}};

    polymorphic.invoke(static_cast<IError*>(nullptr));
    polymorphic.invoke(static_cast<IError*>(&other));
    polymorphic.invoke(static_cast<IError*>(&matching));
    REQUIRE(handler.calls == 0);

    matching.details.x = 3;
    polymorphic.invoke(static_cast<IError*>(&matching));
    REQUIRE(handler.calls == 1);
    REQUIRE(matching.details.x == 4);
}

TEST_CASE("Dispatch snapshot allocation failure propagates without invoking callbacks") {
    auto& list = DispatchData::getDelegates();
    int calls{};
    auto handler = std::make_shared<Handler>([&](IError&) { ++calls; });
    REQUIRE(list.add(handler));
    ErrorObj<DispatchData> error{DispatchData{9}};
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

TEST_CASE("Polymorphic cloning propagates both outer and inner allocation failures for existing detail types") {
    auto verify_allocation_failures = []<class T>(ErrorObj<T>& source) {
        T* const original = &source.details;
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
            REQUIRE(&source.details == original);
        }
        auto erased = source.clone();
        auto* cloned = dynamic_cast<ErrorObj<T>*>(erased.get());
        REQUIRE(cloned != nullptr);
        REQUIRE(&cloned->details != original);
    };
    ErrorObj<Data> immutable{30};
    ErrorObj<double> fraction{2.25};
    ErrorObj<DispatchData> dispatch{DispatchData{9}};
    ErrorObj<Cloneable> clonable;
    clonable.details.count = 23;
    verify_allocation_failures(immutable);
    verify_allocation_failures(fraction);
    verify_allocation_failures(dispatch);
    verify_allocation_failures(clonable);
}

TEST_CASE("Constructing details preserves exception safety across default, const-copy, and forwarded arguments") {
    // These are already-instantiated production constructor paths. A failed
    // allocation must propagate before a partially constructed object escapes.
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
    auto verify_construct = []<class T, class Arg>(Arg&& arg) {
        bool caught = false;
        {
            syerror_test_faults::ScopedFailure fault{0};
            try { ErrorObj<T> unused{std::forward<Arg>(arg)}; (void)unused; }
            catch (const std::bad_alloc&) { caught = true; }
        }
        REQUIRE(caught);
        ErrorObj<T> valid{std::forward<Arg>(arg)};
        (void)valid;
    };
    verify_default.template operator()<NonCopy>();
    verify_default.template operator()<Cloneable>();
    verify_construct.template operator()<Data>(39);
    verify_construct.template operator()<int>(28);
    verify_construct.template operator()<double>(3.75);
    verify_construct.template operator()<DispatchData>(DispatchData{7});
    const Data frozen{83};
    verify_construct.template operator()<Data>(frozen);
}

TEST_CASE("Excluded errors retain identity and exclusions through partial copy and clone failures") {
    auto handler = std::make_shared<Handler>([](IError&) {});
    ErrorObj<Data> immutable{17};
    ErrorObj<DispatchData> dispatch{DispatchData{8}};
    ErrorObj<NonCopy> noncopyable;
    ErrorObj<Cloneable> clonable;
    ErrorObj<double> fractional{0.25};
    syerror_test_faults::verify_excluded_copy_and_clone(immutable, handler);
    syerror_test_faults::verify_excluded_copy_and_clone(dispatch, handler);
    syerror_test_faults::verify_excluded_copy_and_clone(noncopyable, handler);
    syerror_test_faults::verify_excluded_copy_and_clone(clonable, handler);
    syerror_test_faults::verify_excluded_copy_and_clone(fractional, handler);
}
