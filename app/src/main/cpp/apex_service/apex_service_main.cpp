// Minimal android.apex.IApexService ("apexservice") for flattened APEXes in
// rootless mode. Reports every flattened /apex/<name> directory as an active
// preinstalled system APEX so PackageManagerService natively scans
// /apex/<name>/{priv-app,app} with canonical /apex/<name>/... codePaths
// (required by WifiContext, ConnectivityResources, PermissionController, etc.).

#include <android/binder_ibinder.h>
#include <android/binder_manager.h>
#include <android/binder_parcel.h>
#include <android/binder_process.h>
#include <android/log.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/system_properties.h>

#include <algorithm>
#include <cstdio>
#include <unistd.h>
#include <cstring>
#include <string>
#include <vector>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "vine_apex", __VA_ARGS__)

namespace {

std::vector<std::string> g_apexes;

void scan_flattened_apexes() {
    g_apexes.clear();
    DIR* d = opendir("/apex");
    if (!d) return;
    while (dirent* e = readdir(d)) {
        const std::string n = e->d_name;
        if (n == "." || n == ".." || n.find('.') == std::string::npos) continue;
        struct stat st{};
        if (stat(("/apex/" + n).c_str(), &st) == 0 && S_ISDIR(st.st_mode)) {
            g_apexes.push_back(n);
        }
    }
    closedir(d);
    std::sort(g_apexes.begin(), g_apexes.end());
}

// Mirrors apexd's per-partition ApexInfo.partition. VintfObject merges a
// system-APEX VINTF fragment into the framework manifest and a vendor-APEX
// fragment into the device manifest; a fragment whose schema type does not
// match the target manifest makes the whole manifest parse fail. Flattened
// APEXes lose their source partition directory, so infer it from the VINTF
// fragment type the APEX ships (device -> VENDOR, framework -> SYSTEM).
std::string apex_partition(const std::string& name) {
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

void write_apex_info_list_xml() {
    const char* tmp = "/apex/apex-info-list.xml.tmp";
    FILE* f = std::fopen(tmp, "wb");
    if (!f) return;
    std::fprintf(f, "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<apex-info-list>\n");
    for (const auto& n : g_apexes) {
        const std::string partition = apex_partition(n);
        std::fprintf(
            f,
            "    <apex-info moduleName=\"%s\" modulePath=\"/apex/%s\" "
            "preinstalledModulePath=\"/system/apex/%s\" versionCode=\"1\" "
            "versionName=\"1\" isFactory=\"true\" isActive=\"true\" "
            "lastUpdateMillis=\"0\" provideSharedApexLibs=\"false\" "
            "activeApexChanged=\"false\" partition=\"%s\" />\n",
            n.c_str(), n.c_str(), n.c_str(), partition.c_str());
    }
    std::fprintf(f, "</apex-info-list>\n");
    std::fclose(f);
    std::rename(tmp, "/apex/apex-info-list.xml");
}

void write_apex_info(AParcel* out, const std::string& name) {
    AParcel_writeInt32(out, 1);  // non-null parcelable
    const int32_t start = AParcel_getDataPosition(out);
    AParcel_writeInt32(out, 0);  // placeholder size

    const std::string mp = "/apex/" + name;
    const std::string pmp = "/system/apex/" + name;
    AParcel_writeString(out, name.c_str(), static_cast<int32_t>(name.size()));
    AParcel_writeString(out, mp.c_str(), static_cast<int32_t>(mp.size()));
    AParcel_writeString(out, pmp.c_str(), static_cast<int32_t>(pmp.size()));
    AParcel_writeInt64(out, 1);
    AParcel_writeString(out, "1", 1);
    AParcel_writeBool(out, true);   // isFactory
    AParcel_writeBool(out, true);   // isActive
    AParcel_writeBool(out, false);  // hasClassPathJars
    AParcel_writeBool(out, false);  // activeApexChanged
    AParcel_writeInt32(out, apex_partition_enum(apex_partition(name)));  // Partition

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
    // 4 = getSessions, 7 = getActivePackages, 8 = getAllPackages, 20 = markBootCompleted.
    AParcel_writeInt32(out, 0);  // EX_NONE
    if (code == 7) {             // getActivePackages()
        AParcel_writeInt32(out, static_cast<int32_t>(g_apexes.size()));
        for (const auto& n : g_apexes) write_apex_info(out, n);
    } else if (code == 4 || code == 6 || code == 8) {
        // getSessions / getStagedApexInfos / getAllPackages -> empty array
        // (getAllPackages empty prevents PackageParser from trying to unzip flattened dirs)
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
    LOGI("vine_apex_service: serving %zu flattened apexes", g_apexes.size());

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
