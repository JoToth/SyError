# Self-contained examples; no Catch2 or JoToth dependencies are needed.
set(SYERROR_RUNNABLE_EXAMPLES
    basic_wrapping
    typed_routing
    snapshot_reconfiguration
    selective_exclusions
    cloning_strategies
    legacy_bridge
    concurrent_dispatch
    legacy_converter
)

find_package(Threads REQUIRED)

foreach(example IN LISTS SYERROR_RUNNABLE_EXAMPLES)
    add_executable(syerror_example_${example} "${example}.cpp")
    target_link_libraries(syerror_example_${example} PRIVATE SyError::SyError)
    if(example STREQUAL "concurrent_dispatch")
        target_link_libraries(syerror_example_${example} PRIVATE Threads::Threads)
    endif()
    if(BUILD_TESTING)
        add_test(NAME syerror_example_${example} COMMAND syerror_example_${example})
    endif()
endforeach()
