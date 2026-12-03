# Self-checking documentation snippets

These four runnable programs are small examples used in the documentation. They deliberately have ordinary `main()` functions and return a nonzero exit status if an API behavior differs from the documented expectation.

| File | Guide |
| --- | --- |
| [`quick_start.cpp`](quick_start.cpp) | [Getting started](../getting-started.md) |
| [`ownership.cpp`](ownership.cpp) | [Ownership and cloning](../ownership-and-cloning.md) |
| [`delegates.cpp`](delegates.cpp) | [Delegates and dispatch](../delegates-and-dispatch.md) |
| [`converter.cpp`](converter.cpp) | [Converters](../converters.md) |

From the repository root run `./scripts/docs_smoke.sh`. It uses GCC by default (`CXX` can select another C++20 compiler), checks the snippets and local Markdown links, and requires no test framework or network.
