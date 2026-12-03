# SyError v1 documentation

SyError is a small, **result-neutral**, header-only C++20 library. It wraps application-owned result/error details in a polymorphic interface, optionally dispatches those objects through typed delegates, and adapts them to legacy representations. It does **not** decide whether a result is success or failure.

## Start here

| Guide | Read when… |
| --- | --- |
| [Getting started](getting-started.md) | You want to install the header and write your first program |
| [Ownership and cloning](ownership-and-cloning.md) | You need to understand references, copying, lifetime and polymorphic cloning |
| [Delegates and dispatch](delegates-and-dispatch.md) | You are registering handlers, filtering errors or excluding a handler for one object |
| [Converters and legacy adapters](converters.md) | You want to map an `ErrorObj` into an existing type |
| [Concurrency and exceptions](concurrency-and-exceptions.md) | You need the precise threading and failure-propagation rules |
| [API reference](api-reference.md) | You want signatures, constraints and return values in one place |
| [FAQ and design boundaries](faq.md) | You are deciding whether SyError fits your use case |

## Runnable learning material

- [`docs/snippets/`](snippets/) contains short, self-checking programs that correspond to the guides.
- [`examples/`](../examples/README.md) contains eight runnable application-oriented demonstrations, plus an optional SyLog integration source.
- From the repository root, `./scripts/docs_smoke.sh` builds and executes the guide snippets and checks local Markdown links. `./scripts/examples_smoke.sh` runs the application examples.

## Public API and versioning

- **v1 API contract:** [API reference](api-reference.md), based on the checked-in `include/syerror/SyError.hpp`.
- **Usage guarantees:** [Ownership and cloning](ownership-and-cloning.md), [Delegates and dispatch](delegates-and-dispatch.md), and [Concurrency and exceptions](concurrency-and-exceptions.md).

All snippets target the checked-in public header. The core library requires C++20 and RTTI; neither Catch2 nor cppdeps is a runtime dependency.
