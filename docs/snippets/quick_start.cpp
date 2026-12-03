// Build: g++ -std=c++20 -Iinclude docs/snippets/quick_start.cpp -o quick_start
#include <syerror/SyError.hpp>

#include <memory>

struct ServiceEvent {
    int code;
    static syerror::DelegateList& getDelegates() {
        static syerror::DelegateList list;
        return list;
    }
};

using ServiceResult = syerror::ErrorObj<ServiceEvent>;

struct Observer final : syerror::TypedErrorHandlerDelegate<ServiceResult> {
    int count{};
    int last_code{};
    void callback(ServiceResult& result) override {
        ++count;
        last_code = result.details.code;
    }
};

int main() {
    auto observer = std::make_shared<Observer>();
    auto& registry = ServiceEvent::getDelegates();
    if (!registry.add(observer)) return 1;

    ServiceResult result{ServiceEvent{503}};
    if (observer->count != 0) return 2;  // Dispatch is not automatic.
    result.invokeDelegates();
    const bool success = observer->count == 1 && observer->last_code == 503;
    if (!registry.remove(observer)) return 3;
    return success ? 0 : 4;
}
