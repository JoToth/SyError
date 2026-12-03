// An API client: select retryable HTTP failures and audit every dispatch.
#include <syerror/SyError.hpp>

#include <iostream>
#include <memory>
#include <string>

struct ApiFailure {
    int http_status;
    std::string endpoint;

    static syerror::DelegateList& getDelegates() {
        static syerror::DelegateList delegates;
        return delegates;
    }
};

using ApiError = syerror::ErrorObj<ApiFailure>;

struct RetryPolicy final : syerror::TypedErrorHandlerDelegate<ApiError> {
    int retries{};
    [[nodiscard]] bool canApply(const ApiError& e) const override {
        return e.details.http_status >= 500;
    }
    void callback(ApiError& e) override {
        ++retries;
        std::cout << "retry scheduled for " << e.details.endpoint << '\n';
    }
};

struct AuditTrail final : syerror::ErrorHandlerDelegate {
    int received{};
    void invoke(syerror::IError&) override { ++received; }
};

// RTTI dispatch also accepts a derived error wrapper.
struct SpecializedApiError : ApiError {
    using ApiError::ApiError;
};

int main() {
    auto retry = std::make_shared<RetryPolicy>();
    auto audit = std::make_shared<AuditTrail>();
    auto& registry = ApiFailure::getDelegates();
    if (!registry.add(retry) || !registry.add(audit)) return 1;

    ApiError not_found{ApiFailure{404, "/users/17"}};
    ApiError server_failure{ApiFailure{503, "/billing"}};
    SpecializedApiError gateway_failure{ApiFailure{502, "/inventory"}};
    not_found.invokeDelegates();
    server_failure.invokeDelegates();
    gateway_failure.invokeDelegates();

    // Both IError* and IError& entry points preserve virtual dispatch.
    syerror::ErrorHandlerDelegate& base = *retry;
    base.invoke(static_cast<syerror::IError*>(nullptr)); // No-op.
    syerror::ErrorObj<int> unrelated{42};
    base.invoke(static_cast<syerror::IError*>(&unrelated)); // Wrong dynamic type: ignored.

    const bool success = retry->retries == 2 && audit->received == 3;
    if (!registry.remove(retry) || !registry.remove(audit)) return 2;
    std::cout << "audited=" << audit->received << " retries=" << retry->retries << '\n';
    return success ? 0 : 3;
}
