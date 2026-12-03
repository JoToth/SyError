// Two requests share a global delegate list, but each error carries independent exclusions.
#include <syerror/SyError.hpp>

#include <iostream>
#include <memory>

struct OrderFailure {
    int order_id;
    static syerror::DelegateList& getDelegates() {
        static syerror::DelegateList delegates;
        return delegates;
    }
};
using OrderError = syerror::ErrorObj<OrderFailure>;

struct Counter final : syerror::TypedErrorHandlerDelegate<OrderError> {
    int calls{};
    void callback(OrderError&) override { ++calls; }
};

int main() {
    auto telemetry = std::make_shared<Counter>();
    auto notification = std::make_shared<Counter>();
    auto& list = OrderFailure::getDelegates();
    if (!list.add(telemetry) || !list.add(notification)) return 1;

    // Aliases pointing at the same delegate are not duplicate registrations.
    syerror::DelegateList::Handler alias(telemetry, telemetry.get());
    if (list.add(alias)) return 2;

    OrderError private_order{OrderFailure{101}};
    OrderError public_order{OrderFailure{102}};
    if (!private_order.excludeDelegate(notification)) return 3;
    if (private_order.excludeDelegate(notification)) return 4; // Already excluded.

    private_order.invokeDelegates(); // telemetry only
    public_order.invokeDelegates();  // both
    if (telemetry->calls != 2 || notification->calls != 1) return 5;

    // Copying carries exclusions by value, not through shared mutable state.
    OrderError editable_copy{private_order};
    if (!editable_copy.includeDelegate(notification)) return 6;
    editable_copy.invokeDelegates(); // both
    private_order.invokeDelegates(); // telemetry only, still excluded
    if (telemetry->calls != 4 || notification->calls != 2) return 7;

    if (!list.remove(alias) || !list.remove(notification)) return 8;
    std::cout << "telemetry=" << telemetry->calls
              << " notifications=" << notification->calls << '\n';
}
