/* Waydroid host-hwbinder ABI shim for non-Waydroid system images.
 *
 * The Waydroid arm64 vendor (lineage-20 based) builds its HIDL HAL libraries
 * against Waydroid's patched libhidlbase (libhwbinder combined in, "host
 * hwbinder" support), which adds two symbols to the VNDK libhidlbase ABI:
 *
 *   android::hardware::IBinder::isHostHwBinder()
 *   android::hardware::IInterface::isHostHwBinder(const IInterface*)
 *
 * System images without Waydroid's patch (e.g. NothingOS / ColorOS GSIs)
 * lack them, so every vendor HIDL service fails to link with
 *   cannot locate symbol "_ZN7android8hardware7IBinder14isHostHwBinderEv"
 *
 * Returning false selects the normal local hwbinder path; this runtime
 * provides hwbinder through /dev/binderfs, there is no host_hwbinder driver.
 *
 * Build (NDK):
 *   aarch64-linux-android26-clang -shared -fPIC -O2 \
 *     -Wl,-soname,libwaydroid_compat.so -o libwaydroid_compat.so \
 *     tools/compat/waydroid_compat.c
 *
 * The companion prebuilt app/src/main/jniLibs/arm64-v8a/libwaydroid_vndk33_hidlbase.so
 * is the image's own /apex/com.android.vndk.v33/lib64/libhidlbase.so with
 *   patchelf --add-needed libwaydroid_compat.so
 * applied, installed as /vendor/lib64/libhidlbase.so (the vendor namespace
 * searches /vendor/lib64 before the VNDK APEX). */
__attribute__((visibility("default"))) int ibinder_is_host(void)
    __asm__("_ZN7android8hardware7IBinder14isHostHwBinderEv");
int ibinder_is_host(void) { return 0; }

__attribute__((visibility("default"))) int iinterface_is_host(const void *p)
    __asm__("_ZN7android8hardware10IInterface14isHostHwBinderEPKS1_");
int iinterface_is_host(const void *p) { (void)p; return 0; }
