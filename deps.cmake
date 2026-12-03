# Declared through JoToth/cppdeps v1.1.0 API (in-tree dependency mode).
# Tests only: the SyError library itself has no runtime dependencies.
cppdeps_add(
    NAME Catch2
    PROVIDES Catch2::Catch2WithMain
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    TAG v3.8.1
    BUILD CMAKE_ADD_SUBDIRECTORY
    CMAKE_OPTIONS
        CATCH_BUILD_TESTING=OFF
        CATCH_BUILD_EXAMPLES=OFF
        CATCH_INSTALL_DOCS=OFF
        CATCH_INSTALL_EXTRAS=ON
)
