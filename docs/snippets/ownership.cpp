#include <syerror/SyError.hpp>

#include <memory>

struct PlainDetails { int value; };
struct MoveOnlyDetails {
    std::unique_ptr<int> value;
    explicit MoveOnlyDetails(int n) : value(std::make_unique<int>(n)) {}
    MoveOnlyDetails(const MoveOnlyDetails&) = delete;
    MoveOnlyDetails(MoveOnlyDetails&&) = default;
};

int main() {
    PlainDetails external{7};
    syerror::ErrorObj<PlainDetails> borrowed{external};
    syerror::ErrorObj<PlainDetails> owned{PlainDetails{8}};
    if (&borrowed.details != &external || borrowed.details.value != 7) return 1;
    borrowed.details.value = 9;
    if (external.value != 9) return 2;

    // Copying a borrowed, copyable error creates an owned independent object.
    syerror::ErrorObj<PlainDetails> copied{borrowed};
    external.value = 10;
    if (copied.details.value != 9 || &copied.details == &external) return 3;

    // Noncopyable, non-clonable details are borrowed by wrapper copies/clones.
    syerror::ErrorObj<MoveOnlyDetails> source{MoveOnlyDetails{100}};
    syerror::ErrorObj<MoveOnlyDetails> another{source};
    std::unique_ptr<syerror::IError> cloned = source.clone();
    auto* typed_clone = dynamic_cast<syerror::ErrorObj<MoveOnlyDetails>*>(cloned.get());
    if (!typed_clone || &source.details != &another.details ||
        &source.details != &typed_clone->details) return 4;
    *another.details.value = 101;
    if (*source.details.value != 101 || *typed_clone->details.value != 101) return 5;

    // Keep source alive until borrowed clone and copy are no longer used.
    (void)owned;
    return 0;
}
