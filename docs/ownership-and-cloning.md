# Ownership, copying and polymorphic cloning

**The most important rule:** `ErrorObj<T>::details` is always a public `T&`. Its type does not tell you whether it owns the object. If a copy or clone borrows, *you* must keep the actual referent alive.

A checked, runnable walkthrough is [`snippets/ownership.cpp`](snippets/ownership.cpp). The more realistic demonstration is [`examples/cloning_strategies.cpp`](../examples/cloning_strategies.cpp).

## Construction rules

| Construction | Result | Important condition |
| --- | --- | --- |
| `ErrorObj<T> x;` | Owns a default-constructed `T` | `T` must be default-initializable |
| `ErrorObj<T> x{args...};` | Normally owns a newly constructed `T` | Selected constructor must be valid; see lvalues below |
| `ErrorObj<T> x{mutable_t};` | **Borrows** the mutable `T` lvalue | The referent must outlive the wrapper |
| `ErrorObj<T> x{std::ref(mutable_t)};` | Borrows the same object | The referent must outlive the wrapper |
| `ErrorObj<T> x{const_t};` | Owns a *copy* of `T` | `T` must be copy-constructible; otherwise does not compile |
| `ErrorObj<T> x{T{...}};` | Owns a newly constructed `T` | The forwarding constructor must be viable |

For clarity, distinguish borrowing and owning at the call site. A mutable `T&` constructor is intentionally non-owning; it does not secretly copy the value.

```cpp
struct Details { int value; };
Details external{7};
syerror::ErrorObj<Details> borrowed{external};      // external remains owner
syerror::ErrorObj<Details> owned{Details{7}};       // wrapper owns a Details
borrowed.details.value = 8;                        // external.value == 8
```

A `const ErrorObj<T>` is **not** a read-only view of its details: `details` is a `T&` reference member even when the wrapper itself is const. Apply const-correctness to the underlying data separately.

## Copy and clone choose the same strategy

Both `ErrorObj<T>`'s copy constructor and its virtual `clone()` first inspect the *detail type* `T`:

| `T` supports… | What copy and `clone()` do | Are details independent? |
| --- | --- | --- |
| `T::clone() const -> std::unique_ptr<T>` | Prefer `T::clone()` | Yes, **if** it returns a distinct object |
| Otherwise, `T` is copy-constructible | Construct a fresh `T` | Yes |
| Neither of the above | Store a borrowed reference to the original `details` | **No** |
| `T::clone()` returns `nullptr` | Borrow original `details` as fallback | **No** |

`IClonable<T>` is the C++20 concept checking the precise `const T&` clone signature. If `T` is copyable **and** clonable, the `T::clone()` route takes precedence. A copy made **from a borrowed wrapper** still follows the table; copyable details therefore become owned in the copy.

`clone()` returns `std::unique_ptr<syerror::IError>`. The static return type is polymorphic; use `dynamic_cast` if you need to recover the concrete wrapper type. The default `ErrorObj<T>::clone()` produces another `ErrorObj<T>`; **if you derive a class from `ErrorObj<T>` and add extra state, override `clone()` if that state must be preserved**, or the derived portion is sliced.

## The dangling-reference pitfall

This is **unsafe** after the scope ends:

```cpp
std::unique_ptr<syerror::IError> dangling;
{
    syerror::ErrorObj<MoveOnlyDetails> source{/* ... */};
    dangling = source.clone(); // borrows when MoveOnlyDetails is neither clonable nor copyable
}
// Do not use dangling's details: source's owned details were destroyed.
```

`MoveOnlyDetails` is illustrative here; see the fully compilable [ownership snippet](snippets/ownership.cpp) for the concrete type. This is a lifetime requirement, not an allocation or garbage-collection feature. The same issue arises with a `T::clone()` that returns `nullptr` and with wrappers borrowing external data.

## Move, assignment and exclusions

Moving an `ErrorObj` transfers its owned allocation (if present), its `details` reference binding and its exclusion state. The source may be destroyed after the move; using other operations on a moved-from wrapper is unsupported. **Copy and move assignment are deleted** because `details` cannot be rebound safely by assignment.

Each copied/cloned wrapper gets a **separate exclusion state**, carrying over the same delegate identities. Editing the copy's exclusions cannot change the original's exclusions, even if the two wrappers borrow the same details.

## Checklist

- Are you storing a wrapper after the function that created its `details` returns? Confirm its actual ownership, not merely that the wrapper is copyable.
- Does your `T::clone()` sometimes return null? Treat that case as borrowing, not as an empty result.
- Does a derived wrapper add fields? Decide whether it needs its own `clone()` override.
- Are errors exchanged across threads? Separate **detail lifetime and mutation** from registry thread safety. See [Concurrency and exceptions](concurrency-and-exceptions.md).
