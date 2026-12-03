# FAQ and design boundaries

### Is SyError a replacement for `std::expected`, exceptions, or an application's `Result<T>`?

No. It is **result-neutral**: `ErrorObj<T>` wraps application-defined data, without determining success or failure. You can use it alongside exceptions, `std::expected` or your own result type. SyError does not decide when to handle the object or translate a thrown exception into an error value.

### Why is `details` a public reference rather than a value or accessor?

This is the v1 API contract: `result.details.field` works for both internally owned and externally borrowed details. The trade-off is that **ownership is not apparent from the member type**. See [Ownership and cloning](ownership-and-cloning.md).

### Does `const ErrorObj<T>` prevent changing its details?

No. Its public `details` member remains `T&`. `const` on the wrapper does not make the referenced object const. Enforce detail immutability in the application if needed.

### Does every `Type` need to implement `getDelegates()`?

No. It is only required when you call `invokeDelegates()` on `ErrorObj<Type>`. You can use SyError only for polymorphic wrapping and cloning.

### Does calling a constructor or `clone()` automatically notify handlers?

No. Dispatch is **always explicit**; use `invokeDelegates()`.

### Why does a copied noncopyable wrapper still compile?

If `T` has neither a compatible `T::clone()` nor a copy constructor, the **wrapper copies by borrowing the same details**. This is intentional v1 behavior, not a deep copy. The referent must outlive every borrowed wrapper. A `T::clone()` returning `nullptr` also triggers borrowing.

### Is a delegate removed during a callback guaranteed not to be called again in the current pass?

No. A dispatch holds an independent **snapshot**. Removal changes subsequent snapshots, not the current snapshot. An object-specific exclusion is checked just before each handler call and can skip a later handler in the same pass. See [Delegates](delegates-and-dispatch.md).

### Is the delegate registry thread-safe? Are my callbacks?

The **registry operations** are synchronized. Your shared callback data and the `details` objects are not automatically protected; the same wrapper's concurrent dispatch is unsupported. See [Concurrency](concurrency-and-exceptions.md).

### Why is an implicit legacy conversion rejected?

Implicit conversion is opt-in: instantiate `ErrorObj<T, true>` **and** provide the matching `Converter<ErrorObj<T, true>, Target>`. The default `ErrorObj<T>` supports the explicit `syerror::convert<Target>` helper when a converter is available, but not implicit conversion.

### Can a derived error wrapper retain its extra state across `clone()`?

Only if it implements its own appropriate `clone()` override. The inherited `ErrorObj<T>::clone()` produces an `ErrorObj<T>` and does not preserve derived-only members. RTTI typed dispatch can still recognize a derived wrapper at runtime.

### Why such a small repository?

The project scope is deliberate: one C++20 header, the minimum CMake integration, runnable examples and tests. Logging, automatic error classification, result storage policy, and a global error registry are intentionally outside the core library.
