// vine_hal_service IFACE...: serves passthrough HIDL implementations
// as their own (vendor) process, e.g.
//   vine_hal_service android.hardware.audio@4.0::IDevicesFactory \
//                    android.hardware.audio.effect@4.0::IEffectsFactory
// Stands in for a ROM's 32-bit-only HAL services on hosts without
// AArch32: the 64-bit implementations are in the image, only their
// service executables are not. Runs inside the guest and dlopen()s the
// guest's libhidlbase, whose libc++ namespace is std::__1 (the NDK's is
// std::__ndk1). The string layout is the same in both, so the NDK's
// strings are passed straight to the platform's functions, which only
// read them.
#include <cstddef>
#include <cstdarg>
#include <cstdio>
#include <dlfcn.h>
#include <signal.h>
#include <string>

namespace {

using RegisterFn = int (*)(const std::string&, const std::string&, const std::string&);
using ConfigureFn = void (*)(size_t, bool);
using JoinFn = void (*)();
using LogPrintFn = int (*)(int, const char*, const char*, ...);

constexpr int kLogInfo = 4;
constexpr int kLogError = 6;
LogPrintFn g_log_print = nullptr;

// android::hardware::registerPassthroughServiceImplementation(const std::string&, const std::string&, const std::string&)
const char* const kRegister =
    "_ZN7android8hardware40registerPassthroughServiceImplementationERKNSt3__112basic_stringIcNS1_11char_traitsIcEENS1_"
    "9allocatorIcEEEES9_S9_";
// android::hardware::configureRpcThreadpool(size_t, bool)
const char* const kConfigure = "_ZN7android8hardware22configureRpcThreadpoolEmb";
// android::hardware::joinRpcThreadpool()
const char* const kJoin = "_ZN7android8hardware17joinRpcThreadpoolEv";
void log_msg(int prio, const char* fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (g_log_print) {
        g_log_print(prio, "vine_hal_service", "%s", buf);
    } else {
        fprintf(stderr, "vine_hal_service: %s\n", buf);
    }
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: vine_hal_service IFACE...\n");
        return 2;
    }
    signal(SIGPIPE, SIG_IGN);
    if (void* liblog = dlopen("liblog.so", RTLD_LAZY)) {
        g_log_print = reinterpret_cast<LogPrintFn>(dlsym(liblog, "__android_log_print"));
    }
    const char* loaded_from = "libhidlbase.so";
    void* hidl = dlopen(loaded_from, RTLD_NOW);
    if (!hidl) {
        const char* first_err = dlerror();
        const std::string first_msg = first_err ? first_err : "unknown";
        loaded_from = "/vendor/lib64/libhidlbase.so";
        hidl = dlopen(loaded_from, RTLD_NOW);
        if (!hidl) {
            const char* second_err = dlerror();
            log_msg(kLogError, "dlopen libhidlbase failed (default: %s; vendor: %s)",
                    first_msg.c_str(), second_err ? second_err : "unknown");
            return 1;
        }
    }
    auto reg = reinterpret_cast<RegisterFn>(dlsym(hidl, kRegister));
    auto configure = reinterpret_cast<ConfigureFn>(dlsym(hidl, kConfigure));
    auto join = reinterpret_cast<JoinFn>(dlsym(hidl, kJoin));
    if (!reg || !configure || !join) {
        const char* err = dlerror();
        log_msg(kLogError, "libhidlbase (%s) missing symbols: %s",
                loaded_from, err ? err : "unknown");
        return 1;
    }
    configure(16, true);
    int registered = 0;
    for (int i = 1; i < argc; ++i) {
        const std::string iface = argv[i];
        const int rc = reg(iface, iface, "default");
        if (rc == 0) {
            ++registered;
            log_msg(kLogInfo, "registered %s/default via %s", argv[i], loaded_from);
        } else {
            log_msg(kLogError, "cannot register %s/default (rc=%d)", argv[i], rc);
        }
    }
    if (registered == 0) {
        log_msg(kLogError, "no services registered, exiting");
        return 1;
    }
    log_msg(kLogInfo, "registered %d/%d services, joining RPC threadpool", registered, argc - 1);
    join();
    return 1;
}
