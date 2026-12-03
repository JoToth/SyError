# SyError

**Small, header-only C++20 error wrapper and delegate library.**

SyError gives application-specific error details a common polymorphic interface.
Errors can be created from owned or borrowed data, cloned, and explicitly sent
through type-aware handlers. Handlers support predicate filtering, per-error
exclusions, and snapshot-based registration. External converters bridge existing
error representations without coupling the core library to them.

- **C++20**, header-only; no runtime dependencies.
- Optional **Catch2 v3** tests (resolved through JoToth/cppdeps v1.1.0).
- Installable CMake target **`SyError::SyError`**.
- **BSD-3-Clause** license.

## Quick start

```cpp
#include <syerror/SyError.hpp>
#include <memory>

struct NetworkFailure {
    int status;
    static syerror::DelegateList& getDelegates() {
        static syerror::DelegateList delegates;
        return delegates;
    }
};

struct PrintFailure : syerror::TypedErrorHandlerDelegate<syerror::ErrorObj<NetworkFailure>> {
    void callback(syerror::ErrorObj<NetworkFailure>& error) override {
        // Handle error.details.status here.
        (void)error;
    }
};

int main() {
    auto handler = std::make_shared<PrintFailure>();
    auto& delegates = NetworkFailure::getDelegates();
    (void)delegates.add(handler);

    syerror::ErrorObj<NetworkFailure> failure{NetworkFailure{503}};
    failure.invokeDelegates(); // dispatch is explicit
    (void)delegates.remove(handler);
}
```

## Use from CMake

In a checkout:

```cmake
add_subdirectory(path/to/SyError)
target_link_libraries(your_target PRIVATE SyError::SyError)
```

Or install the package, then use `find_package`:

```sh
cmake -S . -B build/install -DBUILD_TESTING=OFF -DSYERROR_USE_CPPDEPS=OFF
cmake --install build/install --prefix /your/install/prefix
```

```cmake
find_package(SyError 1 CONFIG REQUIRED)
target_link_libraries(your_target PRIVATE SyError::SyError)
```

Pass `-DCMAKE_PREFIX_PATH=/your/install/prefix` to the consuming project if
needed. Neither Catch2 nor cppdeps is required for library consumers.

## Documentation

Start with the [documentation guide](docs/README.md). The documentation covers:

- [Getting started](docs/getting-started.md) and the [complete API reference](docs/api-reference.md)
- [Ownership, copying and cloning](docs/ownership-and-cloning.md) — especially the lifetime of borrowed details
- [Typed delegates, filtering, snapshots and exclusions](docs/delegates-and-dispatch.md)
- [External converters](docs/converters.md) and [concurrency/exception guarantees](docs/concurrency-and-exceptions.md)
- [Frequently asked questions](docs/faq.md)

The guides contain **four self-checking C++20 snippets** under [`docs/snippets/`](docs/snippets/).
Compile and execute them, and verify documentation links, with:

```sh
./scripts/docs_smoke.sh
```

The [English API reference](docs/api-reference.md) describes the checked-in v1 public
interface and its behavior. No new runtime dependencies are introduced.

## Examples

Seven standalone, checked C++20 programs and the original compact converter
example are available in [`examples/`](examples/README.md):

| Example | What it demonstrates |
| --- | --- |
| `basic_wrapping` | Owned and borrowed details, copying, polymorphic clone |
| `typed_routing` | Type-aware handlers, `canApply`, derived errors |
| `snapshot_reconfiguration` | Callback-side registry changes and nested dispatch |
| `selective_exclusions` | Per-error handler exclusion and inclusion |
| `cloning_strategies` | Deep clones vs borrowing for noncopyable data |
| `legacy_bridge` | External `Converter` and opt-in implicit conversion |
| `concurrent_dispatch` | Concurrent dispatch and registry snapshots |
| `legacy_converter` | Minimal legacy conversion |

Run all examples without Catch2 or cppdeps:

```sh
./scripts/examples_smoke.sh
```

## Project tests

The repository includes Catch2 v3 tests, compile-time API checks, runnable
examples and a GCC/gcov coverage check. These are development tools, not
runtime dependencies for applications using SyError. Automated checks are
defined in [GitHub Actions](.github/workflows/ci.yml).

For the supported v1 API and its guarantees, see the
[API reference](docs/api-reference.md) and [usage guides](docs/README.md).

## Important lifetime rule

For `Type` values that are neither copyable nor clonable, copies of
`ErrorObj<Type>` and `clone()` **borrow** the original `details`. They do not
extend its lifetime. Keep the referenced object alive for as long as any
borrowed wrapper is used.

## License

BSD-3-Clause. See [`LICENSE`](LICENSE).
