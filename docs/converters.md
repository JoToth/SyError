# External converters and legacy integration

SyError intentionally does **not** choose a legacy representation or provide a universal `operator Target()`. The application supplies a `syerror::Converter<Source, Target>` specialization. This keeps legacy headers and policies outside the core library.

The complete, checked example is [`snippets/converter.cpp`](snippets/converter.cpp). For a real-world adapter, read [`examples/legacy_bridge.cpp`](../examples/legacy_bridge.cpp).

## Define the mapping

```cpp
struct HttpStatus { int code; };
struct OldStatus { int value; };

namespace syerror {
template<>
struct Converter<ErrorObj<HttpStatus>, OldStatus> {
    static OldStatus convert(const ErrorObj<HttpStatus>& source) {
        return {source.details.code};
    }
};
} // namespace syerror
```

`Source` is the **whole wrapper type**, e.g. `ErrorObj<HttpStatus, false>`, not `HttpStatus`. The required callable signature is `static Target convert(const Source&)` with a return type **exactly** `Target`. There is no supplied fallback specialization.

The specialization must be defined and visible before the first conversion use. In practice, place it in an adapter header belonging to the legacy integration layer and include that header in affected translation units.

## Explicit and implicit are different contracts

```cpp
syerror::ErrorObj<HttpStatus> modern{HttpStatus{503}};
OldStatus old = syerror::convert<OldStatus>(modern); // explicit helper
```

The free function `syerror::convert<Target>(source)` is enabled **only when a corresponding specialization exists**, independently of the wrapper's boolean template argument.

Implicit conversion has a second constraint: the wrapper itself must be instantiated as `ErrorObj<T, true>` **and** the converter specialization for that exact source type must exist.

```cpp
namespace syerror {
template<>
struct Converter<ErrorObj<HttpStatus, true>, OldStatus> {
    static OldStatus convert(const ErrorObj<HttpStatus, true>& source) {
        return {source.details.code};
    }
};
} // namespace syerror

syerror::ErrorObj<HttpStatus, true> enabled{HttpStatus{429}};
OldStatus legacy = enabled; // implicit opt-in
```

`ErrorObj<T>` and `ErrorObj<T, true>` are **different source types** and require separate specializations. An explicit specialization for the former does *not* automatically authorize conversion of the latter. The library never makes its constructors implicit.

## Common compilation errors

| Symptom | Likely cause |
| --- | --- |
| `convert<OldStatus>(value)` is not viable | No visible matching `Converter<Source, OldStatus>` specialization or wrong signature |
| `OldStatus old = value;` fails | Implicit mode not enabled, or missing specialization for `ErrorObj<T, true>` |
| The specialization looks correct but is ignored | It names `T` rather than `ErrorObj<T, bool>`, or is defined too late |
| Specialization is considered invalid | Return type differs from `Target`, or `convert` does not accept a `const Source&` |

See the [negative compile-contract tests](../tests/compile_contract/) for concrete examples. Exceptions thrown by a conversion function propagate unchanged; SyError does not catch or reclassify them.

## What converters are *not*

They are not automatic error-to-success conversion, error classification, serializer registration or a replacement for `std::expected`. The mapping is entirely yours. Explicit conversion is the safer default; implicit mode exists to ease integration with APIs that already expect an older type.
