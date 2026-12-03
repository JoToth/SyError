# API reference — SyError v1

Header: `#include <syerror/SyError.hpp>`  
Namespace: `syerror`  
Language: C++20 with RTTI

This reference documents the public v1 interface and its observable behavior as implemented by the checked-in header. Internal `syerror::detail` helpers are not a supported extension API.

## `class IError`

| Signature | Contract |
| --- | --- |
| `virtual ~IError() = default` | Safe polymorphic destruction |
| `virtual std::unique_ptr<IError> clone() const = 0` | Return a heap-allocated polymorphic copy/wrapper |

The base class does **not** expose an outcome status, error category or delegate registry.

## `template<class Type, bool AllowImplicitConversion = false> class ErrorObj : public IError`

**Member types and data:** `using details_type = Type;` and **`Type& details`** (public). The reference may be owned or borrowed; it remains a mutable `Type&` even on a const wrapper.

| Public signature | Contract |
| --- | --- |
| `ErrorObj()` | Requires `std::default_initializable<Type>`; owns a default-created `Type` |
| `explicit ErrorObj(Type& source) noexcept` | Borrows mutable lvalue; never owns it |
| `explicit ErrorObj(std::reference_wrapper<Type>) noexcept` | Borrows mutable referent |
| `explicit ErrorObj(const Type& source)` | Requires `std::copy_constructible<Type>`; owns a copy |
| `template<class... Args> explicit ErrorObj(Args&&...)` | Constrained forwarding constructor; constructs owned `Type` (see [ownership guide](ownership-and-cloning.md) for lvalue behavior) |
| `ErrorObj(const ErrorObj&)` | Applies `Type::clone`, detail copy or borrowed fallback; independently copies exclusions |
| `ErrorObj(ErrorObj&&) noexcept` | Moves ownership/exclusions; moved-from instance should only be destroyed |
| `ErrorObj& operator=(const ErrorObj&) = delete` | Copy assignment unavailable |
| `ErrorObj& operator=(ErrorObj&&) = delete` | Move assignment unavailable |
| `std::unique_ptr<IError> clone() const override` | Polymorphic copy using copy constructor; does not automatically preserve additional derived wrapper fields |
| `bool excludeDelegate(const DelegateList::Handler&)` | `true` only for a new instance-specific exclusion |
| `bool includeDelegate(const DelegateList::Handler&)` | `true` only when removing an existing exclusion |
| `void invokeDelegates()` | Requires `Type::getDelegates() -> DelegateList&`; explicitly dispatches snapshot |
| `template<class Target> operator Target() const` | Available **only** if `AllowImplicitConversion == true` and a matching converter exists |

Constructors do not dispatch. Exclusions do not modify the global per-type registry. The library does not automatically make a detail object immutable or thread-safe.

## `template<class T> concept IClonable`

True when `const T& value` supports `value.clone()` with return type **exactly** `std::unique_ptr<T>`. It is independent of whether the result is null. When true, `T::clone()` is preferred over the `T` copy constructor for wrapper copies.

## `class ErrorHandlerDelegate`

| Signature | Contract |
| --- | --- |
| `virtual ~ErrorHandlerDelegate() = default` | Polymorphic destruction |
| `virtual void invoke(IError&) = 0` | Required general handler entry point |
| `virtual void invoke(IError*)` | Default forwards non-null pointer via reference overload; null is no-op |

A subclass implementing only `invoke(IError&)` may need a `using ErrorHandlerDelegate::invoke;` declaration to expose the pointer overload when calling through that concrete subclass. The overload is always available through an `ErrorHandlerDelegate&` or pointer.

## `template<class Error> class TypedErrorHandlerDelegate : public ErrorHandlerDelegate`

| Signature | Contract |
| --- | --- |
| `void invoke(IError&) override` | RTTI dynamic type match, predicate check, then callback |
| `void invoke(IError*) override` | Non-null forwards through virtual reference entry; null is no-op |
| `virtual bool canApply(const Error&) const` | Defaults to `true`; may reject a matched error |
| `virtual void callback(Error&) = 0` | Implement required processing |

Here `Error` is the **wrapper class**, usually `ErrorObj<T>`. Both callbacks and predicates may throw; the exception propagates. The typed delegate has a private dispatch helper; it is not an extension point.

## `class DelegateList`

`using Handler = std::shared_ptr<ErrorHandlerDelegate>;`

| Signature | Return value / behavior |
| --- | --- |
| `bool add(const Handler&)` | `true` only if a new handler is added; null or duplicate returns false |
| `bool remove(const Handler&)` | `true` only if an existing handler is removed; null/absent returns false |
| `std::vector<Handler> snapshot() const` | Registration-ordered, independent `shared_ptr` vector |

`add`, `remove` and `snapshot` synchronize access to the registry; the user callbacks do not run under this lock. Handlers are identified within the list by `handler.get()`.

## `template<class Source, class Target> struct Converter;`

Declared but **not** generically defined. To provide a conversion, specialize it and supply:

```cpp
static Target convert(const Source& source);
```

The return type must be exactly `Target`. `Source` is the entire `ErrorObj` specialization, including its `AllowImplicitConversion` boolean. Converters are application-owned; see [Converters](converters.md).

## `template<class Target, class Source> Target convert(const Source&)`

Constrained to source/target pairs for which a matching `Converter<Source, Target>::convert(source)` is valid and returns exactly `Target`. Calls the converter and returns the resulting value. It is the **explicit** conversion API and works with either implicit-mode setting.

## Contract highlights

- Result neutrality: no status interpretation or automatic error dispatch.
- RTTI is required for typed handlers.
- Non-copyable details without `T::clone` can still yield copyable wrappers **that borrow details**.
- A null `T::clone()` result also triggers borrowing; the original referent must remain alive.
- A derived `ErrorObj` must override `clone()` to preserve derived-only state.
- Neither thread safety of user callbacks nor cancellation of an existing snapshot is provided.

For examples of the above, see [Getting started](getting-started.md), [Ownership](ownership-and-cloning.md) and [Delegates](delegates-and-dispatch.md).
