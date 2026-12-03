#include <syerror/SyError.hpp>

#include <memory>

struct Event {
    int code;
    static syerror::DelegateList& getDelegates() {
        static syerror::DelegateList list;
        return list;
    }
};
using EventResult = syerror::ErrorObj<Event>;

struct Filter final : syerror::TypedErrorHandlerDelegate<EventResult> {
    int calls{};
    bool canApply(const EventResult& e) const override { return e.details.code >= 500; }
    void callback(EventResult&) override { ++calls; }
};

struct Audit final : syerror::ErrorHandlerDelegate {
    int calls{};
    void invoke(syerror::IError&) override { ++calls; }
};

int main() {
    auto filter = std::make_shared<Filter>();
    auto audit = std::make_shared<Audit>();
    auto& registry = Event::getDelegates();
    if (!registry.add(filter) || !registry.add(audit)) return 1;

    EventResult first{Event{503}};
    EventResult second{Event{404}};
    if (!first.excludeDelegate(audit)) return 2;
    first.invokeDelegates();    // only Filter
    second.invokeDelegates();   // Audit; Filter's predicate rejects 404
    if (filter->calls != 1 || audit->calls != 1) return 3;

    EventResult copied{first}; // independent copy of the exclusion state
    if (!copied.includeDelegate(audit)) return 4;
    copied.invokeDelegates(); // both
    first.invokeDelegates();  // Audit remains excluded on first

    syerror::ErrorHandlerDelegate& base = *filter;
    base.invoke(static_cast<syerror::IError*>(nullptr)); // valid, no-op

    const bool success = filter->calls == 3 && audit->calls == 2;
    if (!registry.remove(filter) || !registry.remove(audit)) return 5;
    return success ? 0 : 6;
}
