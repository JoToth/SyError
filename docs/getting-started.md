# Getting started

**Requirements:** a C++20 compiler with RTTI enabled. The library is header-only; the application needs only `#include <syerror/SyError.hpp>` and the header's include directory. For an installed project, use the exported CMake target `SyError::SyError`.

## 1. Try it without CMake

From the repository root:

```sh
g++ -std=c++20 -Wall -Wextra -Wpedantic -Werror \
  -Iinclude docs/snippets/quick_start.cpp -o /tmp/syerror-quick-start
/tmp/syerror-quick-start
```

The complete program is [quick_start.cpp](snippets/quick_start.cpp). Its essential pattern is:

```cpp
struct ServiceEvent {
    int code;
    static syerror::DelegateList& getDelegates() {
        static syerror::DelegateList list;
        return list;
    }
};

using ServiceResult = syerror::ErrorObj<ServiceEvent>;

struct Observer : syerror::TypedErrorHandlerDelegate<ServiceResult> {
    void callback(ServiceResult& result) override {
        // Observe or handle result.details.code.
    }
};
```

Then register a `std::shared_ptr<Observer>` with `ServiceEvent::getDelegates().add(handler)`, create an `ErrorObj<ServiceEvent>`, and call **`result.invokeDelegates()` explicitly**. Construction alone never invokes callbacks. The example checks the behavior and removes its handler before exiting.

**Naming:** `Type` is application-defined detail data. A `Type` with `getDelegates()` may model an error, a success, an event or another result; SyError never examines the outcome's meaning.

## 2. Embed in a CMake project

If SyError is checked out beside your project:

```cmake
add_subdirectory(path/to/SyError)
target_link_libraries(your_target PRIVATE SyError::SyError)
```

Or install it without its test dependencies:

```sh
cmake -S . -B build/install -DBUILD_TESTING=OFF -DSYERROR_USE_CPPDEPS=OFF
cmake --install build/install --prefix /your/install/prefix
```

In the consuming project's `CMakeLists.txt`:

```cmake
find_package(SyError 1 CONFIG REQUIRED)
target_link_libraries(your_target PRIVATE SyError::SyError)
```

Configure the consumer with `-DCMAKE_PREFIX_PATH=/your/install/prefix` if the installation is not in a standard search location. SyError's exported interface does **not** depend on Catch2 or cppdeps. See [the package smoke test](../scripts/package_smoke.sh) for an executable integration check.

## 3. Understand what you just created

`syerror::ErrorObj<T>` implements `syerror::IError`. Its public `details` member is **`T&`**, so access uses `result.details.code` rather than `result.details().code`. Depending on how the wrapper is constructed, that reference may point to a value owned by the wrapper or to somebody else's object. This distinction matters especially after a copy or clone.

Start with [Ownership and cloning](ownership-and-cloning.md) before retaining copies of a borrowed object. Read [Delegates and dispatch](delegates-and-dispatch.md) for registry semantics and [Converters](converters.md) for legacy integration. For a realistic complete program, see [`examples/typed_routing.cpp`](../examples/typed_routing.cpp).

## 4. Explore working examples

The short, complete programs in [`docs/snippets/`](snippets/) illustrate the
main API concepts. For application-oriented scenarios, see the
[example collection](../examples/README.md). Each program has its own `main()`
and can be built with a C++20 compiler.
