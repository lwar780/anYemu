/* Stand-in for an OEM libcryptfs_hw.so that links a vendor QTI HAL not
 * present in Waydroid's generic vendor image. NothingOS vold needs the
 * DT_NEEDED name but imports no symbols from it, and rootless storage is
 * emulated by libvine_vold_shim. SONAME is set to libcryptfs_hw.so in CMake. */
__attribute__((visibility("default"))) int vine_cryptfs_stub_marker(void) {
    return 0;
}
