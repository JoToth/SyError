# Delegates, filtering, snapshots and exclusions

Delegates are **optional**. An `ErrorObj<T>` can be constructed and cloned without any registry. Calling `invokeDelegates()` is the only operation that requires `T::getDelegates()`.

See the working [typed-routing example](../examples/typed_routing.cpp) and the [delegate guide snippet](snippets/delegates.cpp).

## 1. Define a per-type registry

```cpp
struct Event {
    int code;
    static syerror::DelegateList& getDelegates() {
        static syerror::DelegateList list;
        return list;
    }
};
using EventResult = syerror::ErrorObj<Event>;
```

The registry belongs to the **details type `T`**, not to `ErrorObj<T>` or a global SyError singleton. `getDelegates()` must return a mutable `syerror::DelegateList&` referring to sufficiently long-lived storage. Its absence is diagnosed at compile time **only if** `invokeDelegates()` is used.

## 2. Register generic or typed delegates

`ErrorHandlerDelegate` is the polymorphic base. Implement `void invoke(syerror::IError&)` for a generic observer. `TypedErrorHandlerDelegate<Error>` already performs RTTI matching; implement `void callback(Error&)`, and optionally override `bool canApply(const Error&) const` (default: `true`).

**`Error` means the complete wrapper type**, e.g. `syerror::ErrorObj<Event>`, not `Event` itself. A typed delegate also matches an object whose *dynamic wrapper type* derives from `ErrorObj<Event>`.

`DelegateList::add(shared_ptr)` returns true if a new entry was registered; `remove(shared_ptr)` returns true if an entry was removed. Null handlers and duplicate registrations return false. Registry order is insertion order. Removing and re-adding a handler moves it to the end of the registry. A `shared_ptr` alias with the same `.get()` is treated as the same registered handler.

## 3. Dispatch only when you decide

```cpp
EventResult event{Event{503}};
event.invokeDelegates();
```

One invocation:

1. Copies the type's registry to a `shared_ptr` **snapshot** under its mutex.
2. Releases the registry lock.
3. Walks the snapshot in registration order. Before each call it reads that wrapper's *current* exclusion state.
4. Calls `handler->invoke(IError&)`; typed delegates then check `dynamic_cast`, `canApply`, and `callback`.

A handler added during a callback **does not enter the current snapshot**. A handler removed during a callback remains in that snapshot, so it may still be called later in the current pass. A nested call creates **its own newer snapshot** and can already see the updated registry. The snapshot's `shared_ptr`s keep listed handler objects alive until that invocation ends.

**Important distinction:** snapshot membership is fixed, but per-wrapper exclusions are *live*. An earlier handler can exclude a later handler in the **same** pass. A later inclusion does not replay a handler already skipped. See [`snapshot_reconfiguration.cpp`](../examples/snapshot_reconfiguration.cpp).

## 4. Exclude one handler for one result

```cpp
EventResult special{Event{409}};
(void)special.excludeDelegate(handler);
special.invokeDelegates(); // handler is skipped for this instance
(void)special.includeDelegate(handler);
```

`excludeDelegate` and `includeDelegate` return `true` only if they change the exclusion set. They are idempotent and do not alter the type-wide registry. Exclusions follow **delegate instance identity** (shared ownership identity plus object address), not delegate class name. Removing and re-adding the same instance does not forget its exclusion; another new instance does not inherit it. Exclusions use weak references and **do not keep handlers alive**. Copying an error copies its exclusions into an independent set.

See [`selective_exclusions.cpp`](../examples/selective_exclusions.cpp) for a complete application scenario.

## 5. Pointer overload and specialized behavior

`ErrorHandlerDelegate` has two virtual entry points:

```cpp
virtual void invoke(syerror::IError& error) = 0;
virtual void invoke(syerror::IError* error); // default: null is a no-op
```

The pointer overload forwards non-null pointers through the virtual reference entry point, preserving existing derived `invoke(IError&)` overrides. For a typed delegate, a null pointer never reaches `callback`, and a wrong dynamic type is ignored. Calls to `invoke()` are public API; you can invoke a handler directly without consulting the registry or an error's exclusions.

When deriving a **reference-only** generic handler, C++ overload hiding applies: use `using syerror::ErrorHandlerDelegate::invoke;` if you want to call its pointer overload through the concrete derived type. Calling through an `ErrorHandlerDelegate&` remains available without the `using` declaration.

## 6. Failure and recursion semantics

SyError does not catch exceptions from `canApply()`, `callback()` or a generic handler. The current dispatch stops immediately and the exception propagates; later callbacks in that invocation do not run. Snapshot creation can itself fail (e.g. allocation failure), in which case no callback from that invocation has started.

Recursion is allowed and **not protected against**; cyclic callbacks can recurse indefinitely. A nested invocation of the same error object shares its live exclusions; it does not reset them after returning. In concurrent code, callback state and shared errors need independent synchronization. See [Concurrency and exceptions](concurrency-and-exceptions.md).
