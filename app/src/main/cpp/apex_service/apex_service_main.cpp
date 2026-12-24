// Minimal android.apex.IApexService ("apexservice") for flattened APEXes in
// rootless mode. Reports every flattened /apex/<name> directory as an active
// preinstalled system APEX so PackageManagerService natively scans
// /apex/<name>/{priv-app,app} with canonical /apex/<name>/... codePaths
// (required by WifiContext, ConnectivityResources, PermissionController, etc.).
//
// When opted in via <instance>/debug/apex_packages (synced to
// /apex/.vine_apex_packages_enabled at prep time, or placed in debug/overlay),
// getAllPackages() returns APEXes that have a signed payload-free stub
// container (.vine_apex_stub.apex) along with their real manifest metadata
// (.vine_apex_meta). Already-flattened instances without stubs safely fall
// back to today's behavior (empty getAllPackages) and report it in logcat.

#include <android/binder_ibinder.h>
#include <android/binder_manager.h>
#include <android/binder_parcel.h>
#include <android/binder_process.h>
#include <android/log.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/system_properties.h>
#include <unistd.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "vine_apex", __VA_ARGS__)

namespace {

struct ApexEntry {
    std::string name;
    std::string partition;
    std::string preinstalled_path;
    int64_t version_code = 1;
    std::string version_name = "1";
    bool has_classpath_jars = false;
    bool provide_shared_apex_libs = false;
    bool has_meta = false;
    bool has_stub = false;
    std::string stub_path;
};

std::vector<ApexEntry> g_apexes;
bool g_serve_all_packages = false;
size_t g_stub_count = 0;

// Mirrors apexd's per-partition ApexInfo.partition. Used as fallback for
// already-flattened instances that lack .vine_apex_meta.
std::string infer_apex_partition(const std::string& name) {
    const std::string dir = "/apex/" + name + "/etc/vintf";
    DIR* d = opendir(dir.c_str());
    if (!d) return "SYSTEM";
    std::string result = "SYSTEM";
    while (dirent* e = readdir(d)) {
        if (e->d_name[0] == '.') continue;
        const std::string p = dir + "/" + e->d_name;
        FILE* f = std::fopen(p.c_str(), "rb");
        if (!f) continue;
        char buf[4096];
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        std::fclose(f);
        buf[n] = '\0';
        if (std::strstr(buf, "type=\"device\"")) {
            result = "VENDOR";
            break;
        }
        if (std::strstr(buf, "type=\"framework\"")) result = "SYSTEM";
    }
    closedir(d);
    return result;
}

int apex_partition_enum(const std::string& partition) {
    if (partition == "SYSTEM_EXT") return 1;
    if (partition == "PRODUCT") return 2;
    if (partition == "VENDOR") return 3;
    if (partition == "ODM") return 4;
    return 0;  // SYSTEM
}

bool is_regular_file(const std::string& path) {
    struct stat st{};
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

void load_apex_meta(ApexEntry& entry) {
    entry.partition = infer_apex_partition(entry.name);
    entry.preinstalled_path = "/system/apex/" + entry.name;
    entry.version_code = 1;
    entry.version_name = "1";
    entry.has_classpath_jars = false;
    entry.provide_shared_apex_libs = false;
    entry.has_meta = false;

    const std::string meta_path = "/apex/" + entry.name + "/.vine_apex_meta";
    FILE* f = std::fopen(meta_path.c_str(), "rb");
    if (f) {
        entry.has_meta = true;
        char line[1024];
        while (std::fgets(line, sizeof line, f)) {
            size_t len = std::strlen(line);
            while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
                line[--len] = '\0';
            }
            char* eq = std::strchr(line, '=');
            if (!eq) continue;
            *eq = '\0';
            const char* key = line;
            const char* val = eq + 1;
            if (std::strcmp(key, "partition") == 0 && val[0] != '\0') {
                entry.partition = val;
            } else if (std::strcmp(key, "preinstalled") == 0 && val[0] != '\0') {
                entry.preinstalled_path = val;
            } else if (std::strcmp(key, "versionCode") == 0) {
                char* end = nullptr;
                long long vc = std::strtoll(val, &end, 10);
                if (end != val && vc > 0) entry.version_code = static_cast<int64_t>(vc);
            } else if (std::strcmp(key, "versionName") == 0 && val[0] != '\0') {
                entry.version_name = val;
            } else if (std::strcmp(key, "hasClassPathJars") == 0) {
                entry.has_classpath_jars = (std::strcmp(val, "1") == 0);
            } else if (std::strcmp(key, "provideSharedApexLibs") == 0) {
                entry.provide_shared_apex_libs = (std::strcmp(val, "1") == 0);
            }
        }
        std::fclose(f);
    }

    const std::string stub = "/apex/" + entry.name + "/.vine_apex_stub.apex";
    if (is_regular_file(stub)) {
        entry.has_stub = true;
        entry.stub_path = stub;
    } else {
        entry.has_stub = false;
        entry.stub_path.clear();
    }
}

void scan_flattened_apexes() {
    g_apexes.clear();
    g_stub_count = 0;
    g_serve_all_packages = is_regular_file("/apex/.vine_apex_packages_enabled");

    DIR* d = opendir("/apex");
    if (!d) return;
    while (dirent* e = readdir(d)) {
        const std::string n = e->d_name;
        if (n == "." || n == ".." || n.find('.') == std::string::npos) continue;
        struct stat st{};
        if (stat(("/apex/" + n).c_str(), &st) == 0 && S_ISDIR(st.st_mode)) {
            ApexEntry entry;
            entry.name = n;
            load_apex_meta(entry);
            if (entry.has_stub) ++g_stub_count;
            g_apexes.push_back(std::move(entry));
        }
    }
    closedir(d);
    std::sort(g_apexes.begin(), g_apexes.end(),
              [](const ApexEntry& a, const ApexEntry& b) { return a.name < b.name; });
}

std::string effective_module_path(const ApexEntry& e) {
    if (g_serve_all_packages && e.has_stub) return e.stub_path;
    return "/apex/" + e.name;
}

void write_apex_info_list_xml() {
    const char* tmp = "/apex/apex-info-list.xml.tmp";
    FILE* f = std::fopen(tmp, "wb");
    if (!f) return;
    std::fprintf(f, "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<apex-info-list>\n");
    for (const auto& e : g_apexes) {
        const std::string mp = effective_module_path(e);
        std::fprintf(
            f,
            "    <apex-info moduleName=\"%s\" modulePath=\"%s\" "
            "preinstalledModulePath=\"%s\" versionCode=\"%lld\" "
            "versionName=\"%s\" isFactory=\"true\" isActive=\"true\" "
            "lastUpdateMillis=\"0\" provideSharedApexLibs=\"%s\" "
            "activeApexChanged=\"false\" partition=\"%s\" />\n",
            e.name.c_str(), mp.c_str(), e.preinstalled_path.c_str(),
            static_cast<long long>(e.version_code), e.version_name.c_str(),
            e.provide_shared_apex_libs ? "true" : "false",
            e.partition.c_str());
    }
    std::fprintf(f, "</apex-info-list>\n");
    std::fclose(f);
    std::rename(tmp, "/apex/apex-info-list.xml");
}

void write_apex_info(AParcel* out, const ApexEntry& e) {
    AParcel_writeInt32(out, 1);  // non-null parcelable
    const int32_t start = AParcel_getDataPosition(out);
    AParcel_writeInt32(out, 0);  // placeholder size

    const std::string mp = effective_module_path(e);
    AParcel_writeString(out, e.name.c_str(), static_cast<int32_t>(e.name.size()));
    AParcel_writeString(out, mp.c_str(), static_cast<int32_t>(mp.size()));
    AParcel_writeString(out, e.preinstalled_path.c_str(),
                        static_cast<int32_t>(e.preinstalled_path.size()));
    AParcel_writeInt64(out, e.version_code);
    AParcel_writeString(out, e.version_name.c_str(),
                        static_cast<int32_t>(e.version_name.size()));
    AParcel_writeBool(out, true);   // isFactory
    AParcel_writeBool(out, true);   // isActive
    AParcel_writeBool(out, e.has_classpath_jars);  // hasClassPathJars
    AParcel_writeBool(out, false);  // activeApexChanged
    AParcel_writeInt32(out, apex_partition_enum(e.partition));  // Partition

    const int32_t end = AParcel_getDataPosition(out);
    AParcel_setDataPosition(out, start);
    AParcel_writeInt32(out, end - start);
    AParcel_setDataPosition(out, end);
}

void* on_create(void* args) { return args; }
void on_destroy(void*) {}

binder_status_t on_transact(AIBinder*, transaction_code_t code,
                            const AParcel*, AParcel* out) {
    // IApexService transaction codes (1-based from FIRST_CALL_TRANSACTION):
    // 4 = getSessions, 6 = getStagedApexInfos, 7 = getActivePackages,
    // 8 = getAllPackages, 20 = markBootCompleted.
    AParcel_writeInt32(out, 0);  // EX_NONE
    if (code == 7) {             // getActivePackages()
        AParcel_writeInt32(out, static_cast<int32_t>(g_apexes.size()));
        for (const auto& e : g_apexes) write_apex_info(out, e);
    } else if (code == 8) {      // getAllPackages()
        if (g_serve_all_packages && g_stub_count > 0) {
            AParcel_writeInt32(out, static_cast<int32_t>(g_stub_count));
            for (const auto& e : g_apexes) {
                if (e.has_stub) write_apex_info(out, e);
            }
        } else {
            // Opt-in disabled or legacy flattened instance with no stub zips.
            AParcel_writeInt32(out, 0);
        }
    } else if (code == 4 || code == 6) {
        AParcel_writeInt32(out, 0);
    }
    return STATUS_OK;
}

binder_status_t on_audio_stub_transact(AIBinder*, transaction_code_t,
                                       const AParcel*, AParcel* out) {
    // EX_NONE + zeroed payload: prevents CaptureStateTracker and AudioService
    // from treating the stub as dead and busy-looping at 100% CPU.
    AParcel_writeInt32(out, 0);
    for (int i = 0; i < 16; ++i) AParcel_writeInt32(out, 0);
    return STATUS_OK;
}
}  // namespace

int main() {
    __system_property_set("apexd.status", "starting");
    scan_flattened_apexes();
    write_apex_info_list_xml();
    __system_property_set("apexd.status", "activated");
    size_t meta_count = 0;
    for (const auto& e : g_apexes) {
        if (e.has_meta) ++meta_count;
    }
    LOGI("vine_apex_service: serving %zu flattened apexes (meta=%zu, stubs=%zu, getAllPackages=%s)",
         g_apexes.size(), meta_count, g_stub_count,
         (g_serve_all_packages && g_stub_count > 0) ? "stub" : "empty");
    if (g_serve_all_packages && g_stub_count == 0 && !g_apexes.empty()) {
        LOGI("vine_apex_service: apex_packages requested, but no .vine_apex_stub.apex found "
             "(legacy flattened instance); falling back to empty getAllPackages()");
    }

    ABinderProcess_setThreadPoolMaxThreadCount(2);
    ABinderProcess_startThreadPool();
    AIBinder_Class* cls = AIBinder_Class_define(
        "android.apex.IApexService", on_create, on_destroy, on_transact);
    AIBinder* binder = AIBinder_new(cls, nullptr);
    binder_status_t st = AServiceManager_addService(binder, "apexservice");
    LOGI("AServiceManager_addService(apexservice) = %d", (int)st);
    // Only fake audio when the vendor cannot run a modern HAL (the original
    // Waydroid audio@4.0 vendor on Android 16+ GSIs). With a matched-SDK
    // vendor that ships audio@7.1/AIDL, let the real audioserver serve.
    const bool modern_audio = access("/vendor/lib64/hw/android.hardware.audio@7.1-impl.so", R_OK) == 0;
    if (!modern_audio) {
        AIBinder_Class* af_cls = AIBinder_Class_define(
            "android.media.IAudioFlingerService", on_create, on_destroy, on_audio_stub_transact);
        AIBinder_Class* ap_cls = AIBinder_Class_define(
            "android.media.IAudioPolicyService", on_create, on_destroy, on_audio_stub_transact);
        AServiceManager_addService(AIBinder_new(af_cls, nullptr), "media.audio_flinger");
        AServiceManager_addService(AIBinder_new(ap_cls, nullptr), "media.audio_policy");
    }
    ABinderProcess_joinThreadPool();
    return 0;
}
