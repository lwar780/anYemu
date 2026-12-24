/* Placeholder object used only to give libvine_mapper4.so DT_NEEDED entries
 * for libutils.so and libcutils.so. The passthrough shim resolves
 * android::RefBase and native_handle_t symbols from the guest vendor's
 * libraries at dlopen time, exactly like the stock mapper4-impl libs do.
 */
__attribute__((visibility("default"))) void vine_mapper4_stub_anchor(void) {}
