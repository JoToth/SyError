// Optional application-layer illustration, not part of the SyError library.
// Depends on the JoToth/SyLog public Logger API. Build in a consumer project
// with SyLog (and its Workers dependency) installed/configured.
#include <syerror/SyError.hpp>
#include <sylog/sylog.hpp>

class SyLogDelegate final : public syerror::ErrorHandlerDelegate {
public:
    explicit SyLogDelegate(sylog::Logger& logger) : logger_(logger) {}
    void invoke(syerror::IError&) override {
        logger_.info("SyError delegate invoked");
    }
private:
    sylog::Logger& logger_;
};
