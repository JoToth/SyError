#include <catch2/catch_test_macros.hpp>
#include <syerror/SyError.hpp>

#include <cerrno>
#include <memory>
#include <pthread.h>
#include <system_error>

namespace syerror_test_mutex_faults {
thread_local bool fail_next = false;
thread_local unsigned injected = 0;
void arm() noexcept { injected = 0; fail_next = true; }
void disarm() noexcept { fail_next = false; }
} // namespace syerror_test_mutex_faults

// GCC/Linux test-only link interception: the real unlocked mutex remains intact.
// This models pthread returning an error to std::mutex::lock without creating UB.
extern "C" int __real_pthread_mutex_lock(pthread_mutex_t*) noexcept;
extern "C" int __wrap_pthread_mutex_lock(pthread_mutex_t* mutex) noexcept {
    if (syerror_test_mutex_faults::fail_next) {
        syerror_test_mutex_faults::fail_next = false;
        ++syerror_test_mutex_faults::injected;
        return EINVAL;
    }
    return __real_pthread_mutex_lock(mutex);
}

namespace {
struct Silent : syerror::ErrorHandlerDelegate {
    void invoke(syerror::IError&) override {}
};
}

TEST_CASE("Mutex acquisition failure propagates through add remove snapshot without corrupting registry") {
    auto handler = std::make_shared<Silent>();
    syerror::DelegateList list;

    auto throws_on_lock = [&](auto operation) {
        bool caught = false;
        int error_code = 0;
        syerror_test_mutex_faults::arm();
        try { operation(); }
        catch (const std::system_error& error) {
            caught = true;
            error_code = error.code().value();
        }
        syerror_test_mutex_faults::disarm();
        REQUIRE(caught);
        REQUIRE(error_code == EINVAL);
        REQUIRE(syerror_test_mutex_faults::injected == 1);
    };
    throws_on_lock([&] { (void)list.add(handler); });
    REQUIRE(list.snapshot().empty());
    REQUIRE(list.add(handler));
    throws_on_lock([&] { (void)list.remove(handler); });
    REQUIRE(list.snapshot().size() == 1);
    throws_on_lock([&] { (void)list.snapshot(); });
    REQUIRE(list.snapshot().size() == 1);
    REQUIRE(list.remove(handler));
}
