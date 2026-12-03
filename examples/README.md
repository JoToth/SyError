# SyError v1 — runnable capability examples

For the complete API and behavior contract, see the [documentation guide](../docs/README.md) and [API reference](../docs/api-reference.md).

Each example is a **standalone C++20 program** with `main()`, a realistic use
case and an exit status that detects incorrect behavior. They only require the
header-only `SyError::SyError` target; no test framework is involved.

## Run all examples

From the `SyError/` directory:

```sh
./scripts/examples_smoke.sh
```

This runs a clean GCC build in a temporary directory, using
`-Wall -Wextra -Wpedantic -Werror`, then executes each program. It requires
CMake, a C++20 compiler and (for the concurrent example) C++20 thread support.
No network connection, Catch2 or cppdeps is required.

For an ordinary, persistent build:

```sh
cmake -S . -B build/examples \
    -DBUILD_TESTING=OFF \
    -DSYERROR_USE_CPPDEPS=OFF \
    -DSYERROR_BUILD_EXAMPLES=ON
cmake --build build/examples --parallel
./build/examples/examples/syerror_example_typed_routing
```

`SYERROR_BUILD_EXAMPLES` is **OFF by default**. When enabled alongside
`BUILD_TESTING=ON`, the runnable examples are registered with CTest. Installed
applications do not acquire any example or test dependencies.

## Guide to the examples

| Source | Application scenario | Features illustrated |
| --- | --- | --- |
| [`basic_wrapping.cpp`](basic_wrapping.cpp) | Reporting a database failure | Owned details, mutable borrowing, copying a const lvalue, polymorphic `IError::clone()` |
| [`typed_routing.cpp`](typed_routing.cpp) | API retry and auditing | Shared registry, `TypedErrorHandlerDelegate`, `canApply`, RTTI, derived wrappers, null pointer dispatch |
| [`snapshot_reconfiguration.cpp`](snapshot_reconfiguration.cpp) | Rotating an event observer at runtime | Snapshot semantics, delegate add/remove inside callback, nested dispatch without deadlock |
| [`selective_exclusions.cpp`](selective_exclusions.cpp) | Suppressing a notification for one order | Per-error exclusion/inclusion, copy-independent exclusions, alias registration identity |
| [`cloning_strategies.cpp`](cloning_strategies.cpp) | Deep snapshot vs a live mutable handle | Priority of `T::clone()` and borrow-only fallback for noncopyable `T` |
| [`legacy_bridge.cpp`](legacy_bridge.cpp) | Connecting a new error to a legacy service | External `Converter` specializations, explicit API, opt-in implicit conversion |
| [`concurrent_dispatch.cpp`](concurrent_dispatch.cpp) | Handling work events on several threads | Thread-safe delegate registry snapshots, atomic callback counters, controlled registry change |
| [`legacy_converter.cpp`](legacy_converter.cpp) | Minimal legacy bridge | Original compact converter example, retained unchanged |

### Important API rules illustrated here

**Dispatch is explicit.** Constructing an `ErrorObj<T>` never invokes its
handlers; `error.invokeDelegates()` does. `T::getDelegates()` must supply a
`syerror::DelegateList&` for this member to be usable.

**Handlers are polymorphic.** `TypedErrorHandlerDelegate<Error>` matches the
*error wrapper type*, such as `ErrorObj<ApiFailure>`, not just the details type
`ApiFailure`. `canApply()` further decides whether a matched error should be
handled. Generic delegates inherit from `ErrorHandlerDelegate`.

**The registry uses snapshots.** Callbacks execute without holding the
registry's mutex. A handler added during a callback participates in later or
nested invocations, not in the currently running snapshot.

**Exclusions belong to individual errors.** An excluded delegate remains in
the global registry and can still handle other errors. Copying an error copies
the exclusion state independently of the original.

**Borrowing does not manage lifetime.** When details cannot be copied or
cloned, copying/`clone()` creates a new wrapper referring to the original
details object. The referent must outlive every borrowed wrapper. The
`cloning_strategies` example deliberately keeps `live` alive until its copies
and clone have been destroyed.

**Converters are external.** A `Converter<Source, Target>` specialization
belongs in the integration layer. The default `ErrorObj<T>` forbids implicit
conversion, whereas `ErrorObj<T, true>` enables it **only if** a suitable
specialization exists. Both support `syerror::convert<Target>(source)` when
configured.

### Existing optional integration

[`sylog_delegate.cpp`](sylog_delegate.cpp) demonstrates integrating
JoToth/SyLog in a separate application. It has no `main()`, depends on SyLog,
and is **not** built automatically. Neither SyLog nor Workers becomes a
transitive dependency of SyError.
