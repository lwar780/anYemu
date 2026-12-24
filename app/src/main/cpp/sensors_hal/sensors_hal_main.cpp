/*
 * sensors_hal_main.cpp — Guest-side AIDL sensors HAL for anYemu.
 *
 * Registers android.hardware.sensors.ISensors/default (v2) with servicemanager
 * using binder_ndk, and turns the host sensor snapshots in
 * /run/user/1000/sensors.json (VINE_SENSORS_JSON) into events on the event FMQ
 * that SensorService passes to initialize().
 *
 *   sensors_json_parser  snapshot file written by HostHardwareBridge.kt
 *   sensor_engine        which events are due (rates, on-change, flush)
 *   fmq_ring             shared-memory queue, compatible with libfmq
 *   sensor_layout.h      Event layout
 *
 * The host writes a snapshot once per second. Continuous sensors repeat the
 * latest one at the requested rate (sample and hold), so motion between two
 * snapshots is not visible to the guest.
 *
 * Not supported: direct channels, data injection, dynamic sensors (none exist,
 * so the callback is never invoked) and a kernel wake lock for wake-up events:
 * the guest has no access to /sys/power/wake_lock.
 *
 * CLI diagnostic mode:
 *   vendor.vine.sensors-service --dump [path]
 */
#include "fmq_ring.h"
#include "sensor_engine.h"
#include "sensor_layout.h"
#include "sensors_json_parser.h"
#include "sensors_shm.h"

#include <aidl/android/hardware/common/fmq/MQDescriptor.h>
#include <aidl/android/hardware/common/fmq/SynchronizedReadWrite.h>
#include <android/binder_auto_utils.h>
#include <android/binder_ibinder.h>
#include <android/binder_parcel.h>
#include <android/binder_parcel_utils.h>
#include <android/log.h>

#include <dlfcn.h>
#include <sys/stat.h>
#include <time.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "vine_sensors_hal", __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, "vine_sensors_hal", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "vine_sensors_hal", __VA_ARGS__)

namespace {

using vine::sensors::EventFrame;
using vine::sensors::FmqRing;
using vine::sensors::QueueDescriptor;
using vine::sensors::SensorsSnapshot;
using vine::sensors::SensorTraits;
// The payload type is only a compile-time tag; both queues parcel identically.
using MQDescriptor = ::aidl::android::hardware::common::fmq::MQDescriptor<
    int32_t, ::aidl::android::hardware::common::fmq::SynchronizedReadWrite>;

constexpr const char* kSensorsDescriptor = "android.hardware.sensors.ISensors";
constexpr const char* kSensorsInstance = "android.hardware.sensors.ISensors/default";
constexpr const char* kDefaultSensorsJson = "/run/user/1000/sensors.json";
constexpr int32_t kInterfaceVersion = 2;
// hardware/interfaces/sensors/aidl/aidl_api/android.hardware.sensors/2/.hash
constexpr const char* kInterfaceHash = "8cdc9f2ea08fd57e6c60a600fea28a51a2ff12f9";

// The file changes once per second; checking its mtime more often keeps the
// added latency below that.
constexpr int64_t kFilePollNs = 250'000'000;
constexpr int64_t kShmPollNs = 10'000'000;
constexpr int64_t kShmReopenNs = 1'000'000'000;
constexpr int64_t kDemandHeartbeatNs = 2'000'000'000;
constexpr int64_t kQueueFullRetryNs = 20'000'000;
constexpr auto kStartupWait = std::chrono::seconds(5);

// ISensors.aidl declaration order.
enum : transaction_code_t {
    TX_ACTIVATE = FIRST_CALL_TRANSACTION,
    TX_BATCH,
    TX_CONFIG_DIRECT_REPORT,
    TX_FLUSH,
    TX_GET_SENSORS_LIST,
    TX_INITIALIZE,
    TX_INJECT_SENSOR_DATA,
    TX_REGISTER_DIRECT_CHANNEL,
    TX_SET_OPERATION_MODE,
    TX_UNREGISTER_DIRECT_CHANNEL,
    TX_GET_INTERFACE_VERSION = FIRST_CALL_TRANSACTION + 16777214,
    TX_GET_INTERFACE_HASH = FIRST_CALL_TRANSACTION + 16777213,
};

// Exported by the guest's libbinder_ndk.so but missing from the NDK stubs.
struct PlatformBinder {
    binder_exception_t (*add_service)(AIBinder*, const char*) = nullptr;
    void (*mark_vintf_stability)(AIBinder*) = nullptr;
    bool (*set_max_threads)(uint32_t) = nullptr;
    void (*start_thread_pool)() = nullptr;
    void (*join_thread_pool)() = nullptr;

    bool load() {
        return resolve(add_service, "AServiceManager_addService") &&
               resolve(mark_vintf_stability, "AIBinder_markVintfStability") &&
               resolve(set_max_threads, "ABinderProcess_setThreadPoolMaxThreadCount") &&
               resolve(start_thread_pool, "ABinderProcess_startThreadPool") &&
               resolve(join_thread_pool, "ABinderProcess_joinThreadPool");
    }

private:
    template <typename Fn>
    static bool resolve(Fn& fn, const char* name) {
        fn = reinterpret_cast<Fn>(dlsym(RTLD_DEFAULT, name));
        if (!fn) LOGE("libbinder_ndk has no %s", name);
        return fn != nullptr;
    }
};

int64_t boottime_ns() {
    timespec ts{};
    clock_gettime(CLOCK_BOOTTIME, &ts);
    return ts.tv_sec * 1'000'000'000LL + ts.tv_nsec;
}

class SensorsHal {
public:
    explicit SensorsHal(std::string json_path, std::string shm_path = "", std::string demand_path = "")
        : json_path_(std::move(json_path)),
          shm_path_(shm_path.empty()
                        ? vine::sensors::join_dir_file(vine::sensors::dir_of_path(json_path_),
                                                       vine::sensors::kSensorsShmFileName)
                        : std::move(shm_path)),
          demand_path_(demand_path.empty()
                           ? vine::sensors::join_dir_file(vine::sensors::dir_of_path(json_path_),
                                                          vine::sensors::kSensorsDemandFileName)
                           : std::move(demand_path)) {}

    const std::string& json_path() const { return json_path_; }
    const std::string& shm_path() const { return shm_path_; }
    const std::string& demand_path() const { return demand_path_; }
    void start() { std::thread([this] { run(); }).detach(); }

    // SensorService reads the list once at startup, so give the host bridge a
    // moment to publish its first snapshot.
    void wait_for_sensors() const {
        const auto give_up = std::chrono::steady_clock::now() + kStartupWait;
        while (std::chrono::steady_clock::now() < give_up) {
            SensorsSnapshot snap;
            if (vine::sensors::read_sensors_json_file(json_path_, snap)) {
                if (!snap.available) break;
                for (const auto& s : snap.sensors) {
                    if (s.present) return;
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        LOGW("no host sensors in %s", json_path_.c_str());
    }

    std::vector<vine::sensors::SensorSample> list_sensors() {
        SensorsSnapshot snap;
        const bool ok = vine::sensors::read_sensors_json_file(json_path_, snap);
        std::lock_guard<std::mutex> lock(mu_);
        if (ok) {
            std::vector<vine::sensors::SensorSample> listed;
            for (auto& s : snap.sensors) {
                if (s.present && vine::sensors::sensor_traits(s.type)) {
                    listed.push_back(std::move(s));
                }
            }
            listed_ = std::move(listed);
            engine_.set_sensors(listed_);
        }
        return listed_;
    }

    bool activate(int32_t handle, bool enabled) {
        std::lock_guard<std::mutex> lock(mu_);
        const int64_t now = boottime_ns();
        const bool ok = engine_.activate(handle, enabled, now);
        if (ok) write_demand_locked(now);
        cv_.notify_one();
        return ok;
    }

    bool batch(int32_t handle, int64_t period_ns) {
        std::lock_guard<std::mutex> lock(mu_);
        const bool ok = engine_.batch(handle, period_ns);
        if (ok) write_demand_locked(boottime_ns());
        cv_.notify_one();
        return ok;
    }
    bool flush(int32_t handle) {
        std::lock_guard<std::mutex> lock(mu_);
        const bool ok = engine_.flush(handle);
        cv_.notify_one();
        return ok;
    }

    // Also used when system_server restarts: sensors stop, old queues go away.
    bool initialize(const QueueDescriptor& events, const QueueDescriptor& wake_locks,
                    ndk::SpAIBinder callback) {
        std::lock_guard<std::mutex> lock(mu_);
        engine_.reset();
        write_demand_locked(boottime_ns());
        events_.unmap();
        wake_locks_.unmap();
        callback_ = std::move(callback);
        unacked_wake_events_ = 0;
        written_ = 0;
        refused_ = 0;

        std::string error;
        if (!callback_.get()) {
            LOGE("initialize: null callback");
            return false;
        }
        if (!events_.map(events, error)) {
            LOGE("initialize: event queue: %s", error.c_str());
            return false;
        }
        if (!wake_locks_.map(wake_locks, error)) {
            LOGE("initialize: wake lock queue: %s", error.c_str());
            events_.unmap();
            return false;
        }
        LOGI("initialize: event queue holds %zu events, wake lock queue %zu entries",
             events_.capacity(), wake_locks_.capacity());
        return true;
    }

    void dump(int fd) {
        std::lock_guard<std::mutex> lock(mu_);
        dprintf(fd, "vine_sensors_hal json=%s shm=%s(%s,seq=%u) queue=%zu unread=%zu "
                    "written=%llu refused=%llu unacked_wake=%lld\n",
                json_path_.c_str(), shm_path_.c_str(), shm_.is_open() ? "open" : "fallback",
                last_shm_seq_, events_.capacity(), events_.available_to_read(),
                static_cast<unsigned long long>(written_),
                static_cast<unsigned long long>(refused_),
                static_cast<long long>(unacked_wake_events_));
        for (const auto& [handle, s] : engine_.states()) {
            dprintf(fd, "  handle=%d type=%s active=%d period_ns=%lld last_ts=%lld acc=%d values=",
                    handle, s.traits->type_string, s.active ? 1 : 0,
                    static_cast<long long>(s.period_ns),
                    static_cast<long long>(s.last_timestamp_ns), s.sample.accuracy);
            for (float v : s.sample.values) dprintf(fd, "%.6g ", v);
            dprintf(fd, "\n");
        }
    }

private:
    void run() {
        std::unique_lock<std::mutex> lock(mu_);
        int64_t next_poll = 0;
        int64_t next_shm_reopen = 0;
        int64_t next_demand_heartbeat = 0;
        for (;;) {
            if (!events_.mapped() || !engine_.any_active()) {
                cv_.wait(lock);
                next_poll = 0;
                next_demand_heartbeat = 0;
                continue;
            }
            int64_t now = boottime_ns();
            if (now >= next_demand_heartbeat) {
                write_demand_locked(now);
                next_demand_heartbeat = now + kDemandHeartbeatNs;
            }
            if (now >= next_shm_reopen) {
                shm_.refresh_if_replaced(shm_path_);
                next_shm_reopen = now + kShmReopenNs;
            }
            if (shm_.is_open()) {
                read_shm_if_changed(now);
                next_poll = now + kShmPollNs;
            } else if (now >= next_poll) {
                read_if_changed(now);
                next_poll = now + kFilePollNs;
            }
            drain_wake_locks();

            const uint64_t before = written_;
            const bool all_queued =
                engine_.collect(now, [this](const EventFrame& f, bool wake_up) {
                    if (!events_.write(f)) {
                        if (refused_++ == 0) LOGW("event queue full, reader stalled");
                        return false;
                    }
                    ++written_;
                    if (wake_up) ++unacked_wake_events_;
                    return true;
                });
            if (written_ != before) events_.wake(vine::sensors::kEventQueueReadAndProcess);

            now = boottime_ns();
            const int64_t due = all_queued ? engine_.next_deadline(now) : now + kQueueFullRetryNs;
            const int64_t wait_ns = std::min({due, next_poll, next_demand_heartbeat}) - now;
            if (wait_ns > 0) cv_.wait_for(lock, std::chrono::nanoseconds(wait_ns));
        }
    }

    void read_if_changed(int64_t now) {
        struct stat st{};
        if (stat(json_path_.c_str(), &st) != 0) return;
        if (st.st_ino == file_ino_ && st.st_mtim.tv_sec == file_mtime_.tv_sec &&
            st.st_mtim.tv_nsec == file_mtime_.tv_nsec) {
            return;
        }
        SensorsSnapshot snap;
        if (!vine::sensors::read_sensors_json_file(json_path_, snap)) return;
        file_ino_ = st.st_ino;
        file_mtime_ = st.st_mtim;
        engine_.update(snap, now);
    }
    void read_shm_if_changed(int64_t now) {
        const uint32_t seq = shm_.peek_seq();
        if (seq == last_shm_seq_ && has_shm_snapshot_) return;
        SensorsSnapshot snap;
        uint32_t read_seq = 0;
        if (!shm_.read_snapshot(snap, read_seq)) return;
        if (has_shm_snapshot_ && read_seq == last_shm_seq_) return;
        last_shm_seq_ = read_seq;
        has_shm_snapshot_ = true;
        engine_.update(snap, now);
    }

    void write_demand_locked(int64_t now_ns) const {
        const auto demand = engine_.active_demand();
        const std::string body = vine::sensors::format_sensor_demand(now_ns, demand);
        if (!vine::sensors::write_sensor_demand_atomic(demand_path_, body)) {
            LOGW("failed to write %s", demand_path_.c_str());
        }
    }

    // SensorService acknowledges wake-up events here. The count is only
    // informational, but the queue must be emptied or its writes start failing.
    void drain_wake_locks() {
        int32_t handled = 0;
        while (wake_locks_.read(handled)) {
            unacked_wake_events_ = std::max<int64_t>(0, unacked_wake_events_ - handled);
        }
    }

    const std::string json_path_;
    const std::string shm_path_;
    const std::string demand_path_;
    vine::sensors::ShmReader shm_;
    uint32_t last_shm_seq_ = 0;
    bool has_shm_snapshot_ = false;
    std::mutex mu_;
    std::condition_variable cv_;
    vine::sensors::SensorEngine engine_;
    std::vector<vine::sensors::SensorSample> listed_;
    FmqRing<EventFrame> events_;
    FmqRing<int32_t> wake_locks_;
    ndk::SpAIBinder callback_;
    int64_t unacked_wake_events_ = 0;
    uint64_t written_ = 0;
    uint64_t refused_ = 0;
    ino_t file_ino_ = 0;
    timespec file_mtime_{};
};

binder_status_t reply_status(AParcel* out, binder_exception_t exception) {
    ndk::ScopedAStatus status(exception == EX_NONE ? AStatus_newOk()
                                                   : AStatus_fromExceptionCode(exception));
    return AParcel_writeStatusHeader(out, status.get());
}

binder_status_t reply_known_handle(AParcel* out, bool ok) {
    return reply_status(out, ok ? EX_NONE : EX_ILLEGAL_ARGUMENT);
}

void write_string(AParcel* out, const std::string& s) {
    AParcel_writeString(out, s.c_str(), static_cast<int32_t>(s.size()));
}

void write_sensor_info(AParcel* out, const vine::sensors::SensorSample& s) {
    const SensorTraits& t = *vine::sensors::sensor_traits(s.type);

    // AIDL android.hardware.sensors.SensorInfo parcelable layout.
    AParcel_writeInt32(out, 1);  // non-null parcelable marker
    int32_t size_pos = AParcel_getDataPosition(out);
    AParcel_writeInt32(out, 0);  // placeholder byte size

    AParcel_writeInt32(out, s.handle);
    write_string(out, s.name.empty() ? ("anYemu Host " + s.key) : s.name);
    write_string(out, "anYemu");
    AParcel_writeInt32(out, 1);  // version
    AParcel_writeInt32(out, s.type);
    write_string(out, t.type_string);
    AParcel_writeFloat(out, t.max_range);
    AParcel_writeFloat(out, t.resolution);
    AParcel_writeFloat(out, t.power_ma);
    AParcel_writeInt32(out, t.min_delay_us);
    AParcel_writeInt32(out, 0);  // fifoReservedEventCount
    AParcel_writeInt32(out, 0);  // fifoMaxEventCount
    write_string(out, "");       // requiredPermission
    AParcel_writeInt32(out, t.max_delay_us);
    AParcel_writeInt32(out, t.flags);

    int32_t end_pos = AParcel_getDataPosition(out);
    AParcel_setDataPosition(out, size_pos);
    AParcel_writeInt32(out, end_pos - size_pos);
    AParcel_setDataPosition(out, end_pos);
}

QueueDescriptor borrow(const MQDescriptor& d) {
    QueueDescriptor q;
    q.quantum = d.quantum;
    for (const auto& g : d.grantors) q.grantors.push_back({g.fdIndex, g.offset, g.extent});
    for (const auto& fd : d.handle.fds) q.fds.push_back(fd.get());
    return q;
}

binder_status_t on_initialize(SensorsHal& hal, const AParcel* in, AParcel* out) {
    MQDescriptor events;
    MQDescriptor wake_locks;
    ndk::SpAIBinder callback;
    binder_status_t st = ndk::AParcel_readData(in, &events);
    if (st == STATUS_OK) st = ndk::AParcel_readData(in, &wake_locks);
    if (st == STATUS_OK) st = AParcel_readStrongBinder(in, callback.getR());
    if (st != STATUS_OK) {
        LOGE("initialize: cannot read arguments: %d", st);
        return st;
    }
    return reply_known_handle(
        out, hal.initialize(borrow(events), borrow(wake_locks), std::move(callback)));
}

void* on_create(void* args) {
    return args;
}

void on_destroy(void* /*userData*/) {
    // The HAL object is owned by main().
}

binder_status_t on_transact(AIBinder* binder, transaction_code_t code,
                            const AParcel* in, AParcel* out) {
    auto* hal = static_cast<SensorsHal*>(AIBinder_getUserData(binder));
    if (!hal) return STATUS_UNEXPECTED_NULL;

    binder_status_t st = STATUS_OK;
    int32_t handle = 0;
    switch (code) {
        case TX_ACTIVATE: {
            bool enabled = false;
            if ((st = AParcel_readInt32(in, &handle)) != STATUS_OK) return st;
            if ((st = AParcel_readBool(in, &enabled)) != STATUS_OK) return st;
            LOGI("activate(handle=%d, enabled=%d)", handle, enabled ? 1 : 0);
            return reply_known_handle(out, hal->activate(handle, enabled));
        }
        case TX_BATCH: {
            int64_t period_ns = 0;
            if ((st = AParcel_readInt32(in, &handle)) != STATUS_OK) return st;
            if ((st = AParcel_readInt64(in, &period_ns)) != STATUS_OK) return st;
            // maxReportLatencyNs is irrelevant: the advertised FIFO size is 0.
            return reply_known_handle(out, hal->batch(handle, period_ns));
        }
        case TX_FLUSH: {
            if ((st = AParcel_readInt32(in, &handle)) != STATUS_OK) return st;
            return reply_known_handle(out, hal->flush(handle));
        }
        case TX_GET_SENSORS_LIST: {
            const auto sensors = hal->list_sensors();
            reply_status(out, EX_NONE);
            AParcel_writeInt32(out, static_cast<int32_t>(sensors.size()));
            for (const auto& s : sensors) write_sensor_info(out, s);
            return STATUS_OK;
        }
        case TX_INITIALIZE:
            return on_initialize(*hal, in, out);
        case TX_SET_OPERATION_MODE: {
            int32_t mode = 0;
            if ((st = AParcel_readInt32(in, &mode)) != STATUS_OK) return st;
            // NORMAL only; no sensor advertises DATA_INJECTION.
            return reply_status(out, mode == 0 ? EX_NONE : EX_UNSUPPORTED_OPERATION);
        }
        case TX_CONFIG_DIRECT_REPORT:
        case TX_REGISTER_DIRECT_CHANNEL:
        case TX_UNREGISTER_DIRECT_CHANNEL:
        case TX_INJECT_SENSOR_DATA:
            return reply_status(out, EX_UNSUPPORTED_OPERATION);
        case TX_GET_INTERFACE_VERSION:
            reply_status(out, EX_NONE);
            return AParcel_writeInt32(out, kInterfaceVersion);
        case TX_GET_INTERFACE_HASH:
            reply_status(out, EX_NONE);
            write_string(out, kInterfaceHash);
            return STATUS_OK;
        default:
            return STATUS_UNKNOWN_TRANSACTION;
    }
}

binder_status_t on_dump(AIBinder* binder, int fd, const char** /*args*/, uint32_t /*numArgs*/) {
    auto* hal = static_cast<SensorsHal*>(AIBinder_getUserData(binder));
    if (!hal) return STATUS_UNEXPECTED_NULL;
    hal->dump(fd);
    return STATUS_OK;
}

int dump_file_stdout(const std::string& path) {
    vine::sensors::SensorsSnapshot snap;
    if (!vine::sensors::read_sensors_json_file(path, snap)) {
        std::fprintf(stderr, "vine_sensors_hal: failed to read %s\n", path.c_str());
        return 1;
    }
    std::printf("available=%d timestamp_ms=%lld sensors=%zu\n",
                snap.available ? 1 : 0, static_cast<long long>(snap.timestamp_ms),
                snap.sensors.size());
    for (const auto& s : snap.sensors) {
        std::printf("handle=%d type=%d key=%s present=%d acc=%d ts_ns=%lld values=",
                    s.handle, s.type, s.key.c_str(), s.present ? 1 : 0,
                    s.accuracy, static_cast<long long>(s.timestamp_ns));
        for (size_t i = 0; i < s.values.size(); ++i) {
            std::printf("%s%.6g", i ? "," : "", s.values[i]);
        }
        if (!s.name.empty()) std::printf(" name=%s", s.name.c_str());
        std::printf("\n");
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    const char* env_path = std::getenv("VINE_SENSORS_JSON");
    std::string json_path = (env_path && *env_path) ? env_path : kDefaultSensorsJson;
    const char* env_shm = std::getenv("VINE_SENSORS_SHM");
    std::string shm_path = (env_shm && *env_shm) ? env_shm : "";

    if (argc > 1 && std::strcmp(argv[1], "--dump") == 0) {
        if (argc > 2) json_path = argv[2];
        return dump_file_stdout(json_path);
    }

    PlatformBinder platform;
    if (!platform.load()) return 1;

    SensorsHal hal(json_path, shm_path);

    AIBinder_Class* cls = AIBinder_Class_define(kSensorsDescriptor, on_create, on_destroy, on_transact);
    if (!cls) {
        LOGE("AIBinder_Class_define(%s) failed", kSensorsDescriptor);
        return 1;
    }
    AIBinder_Class_setOnDump(cls, on_dump);

    AIBinder* binder = AIBinder_new(cls, &hal);
    if (!binder) {
        LOGE("AIBinder_new failed");
        return 1;
    }
    platform.mark_vintf_stability(binder);  // ISensors is @VintfStability

    hal.wait_for_sensors();
    hal.start();

    binder_exception_t ex = platform.add_service(binder, kSensorsInstance);
    if (ex != EX_NONE) {
        LOGE("AServiceManager_addService(%s) failed: %d", kSensorsInstance, static_cast<int>(ex));
        return 1;
    }

    LOGI("Registered %s (json=%s)", kSensorsInstance, hal.json_path().c_str());
    platform.set_max_threads(2);
    platform.start_thread_pool();
    platform.join_thread_pool();
    return 0;
}
