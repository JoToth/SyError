# Concurrency, recursion and exception safety

This page describes the guarantees of the **checked-in v1 API**, not generic promises about all uses of `std::shared_ptr` or all C++ objects.

## Thread-safety boundary

| Operation | Library guarantee | Caller responsibility |
| --- | --- | --- |
| `DelegateList::add`, `remove`, `snapshot` | Internally synchronized through a mutex | Keep the registry itself alive |
| Concurrent dispatch on *different* `ErrorObj` objects | Registry snapshots can be taken concurrently | Protect shared handler state and any shared details |
| `invokeDelegates()` on the **same** wrapper from multiple threads | **Not supported** | Serialize calls; especially protect its live exclusions |
| `excludeDelegate`, `includeDelegate` | No internal synchronization | Do not mutate/read exclusions concurrently without external synchronization |
| A single handler called by multiple worker threads | No synchronization around `callback` or `canApply` | Make handler state thread-safe (e.g. atomics, mutexes) |
| `details` access | Public ordinary C++ `T&` | Avoid data races and dangling references |

Callbacks run **after** the registry lock has been released. This allows adding and removing handlers from callbacks without deadlocking the registry itself. Changes do not affect the current snapshot, but will be visible to subsequent or nested calls. A removed handler can still be invoked from an already captured snapshot.

See [`examples/concurrent_dispatch.cpp`](../examples/concurrent_dispatch.cpp), which uses per-thread `ErrorObj` instances and an atomic callback counter. It deliberately coordinates the registry change between worker phases; it does not claim that callbacks or shared detail objects automatically become thread-safe.

## Failure propagation

SyError deliberately does **not** translate exceptions into result objects, swallow them or retry operations.

| Source of exception | Observed behavior |
| --- | --- |
| `T` constructor; `T` copy constructor; `T::clone()` | Construction/copy/clone throws to caller. Source wrapper remains unchanged. |
| Allocation of a new wrapper or new details | Throws normally. No partially constructed wrapper is returned. |
| Registry lock or container allocation during `add`, `remove`, `snapshot` | Exception propagates; normal C++ resource cleanup applies. |
| `canApply`, `callback`, generic `invoke` | Exception propagates immediately; later handlers from this dispatch are not called. |
| `Converter<Source,Target>::convert` | Exception propagates; no automatic recovery or fallback mapping. |

If snapshot allocation fails, no callback in that invocation has started. If a *later* callback throws, earlier callbacks may already have run: dispatch is **not transactional** and cannot roll them back. The `std::shared_ptr` snapshot still ensures normal handler lifetime while stack unwinding occurs.

The internal `detail::Exclusions::include()` and `contains()` helpers are `noexcept` in the checked-in implementation; the public `ErrorObj::includeDelegate()` wrapper itself does **not** declare `noexcept`. **Do not** interpret this as a promise that all registry operations are noexcept: e.g. a lock may throw and `add()`/`snapshot()` may allocate.

## Nested dispatch

Nested calls are supported; each takes its own registry snapshot. However, the library has no recursion limit, cycle detection, queuing or automatic rollback of exclusion changes. If a handler invokes dispatch of the same error repeatedly, the application must detect and stop the cycle.

```text
outer invocation: snapshot [A, B]
A adds C and invokes nested dispatch
nested invocation: snapshot [A, B, C]
outer resumes: still has snapshot [A, B]
```

This describes **registry membership only**. The object's live exclusions are evaluated before every handler call and can change between outer and nested invocations. See [`examples/snapshot_reconfiguration.cpp`](../examples/snapshot_reconfiguration.cpp) and [Delegates and dispatch](delegates-and-dispatch.md).

