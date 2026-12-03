// Basic ownership: own a value, borrow an lvalue, copy a const value, clone via IError.
#include <syerror/SyError.hpp>

#include <iostream>
#include <string>
#include <utility>

struct DatabaseFailure {
    int code{};
    std::string description;
};

int main() {
    syerror::ErrorObj<DatabaseFailure> owned{DatabaseFailure{503, "database unavailable"}};
    DatabaseFailure external{404, "record missing"};
    syerror::ErrorObj<DatabaseFailure> borrowed{external};

    borrowed.details.code = 410; // Borrowed: edits the caller's object.
    if (&borrowed.details != &external || external.code != 410) return 1;

    const DatabaseFailure immutable{401, "access denied"};
    syerror::ErrorObj<DatabaseFailure> independent{immutable}; // Const input is copied.
    if (&independent.details == &immutable || independent.details.code != 401) return 2;

    // Copying a copyable error creates an independent details object.
    syerror::ErrorObj<DatabaseFailure> copied{owned};
    owned.details.code = 504;
    if (copied.details.code != 503 || &copied.details == &owned.details) return 3;

    // A polymorphic caller can clone an error without knowing its concrete type.
    const syerror::IError& polymorphic = owned;
    std::unique_ptr<syerror::IError> cloned = polymorphic.clone();
    auto* restored = dynamic_cast<syerror::ErrorObj<DatabaseFailure>*>(cloned.get());
    if (!restored || restored->details.code != 504 ||
        &restored->details == &owned.details) return 4;

    std::cout << "owned=" << owned.details.code
              << " borrowed=" << external.code
              << " copied=" << copied.details.code
              << " cloned=" << restored->details.code << '\n';
}
