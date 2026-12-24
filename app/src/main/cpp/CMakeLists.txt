cmake_minimum_required(VERSION 3.22.1)

project("vine_runtime" VERSION 0.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Disk images are far bigger than 2 GB, so off_t must be 64 bit on the 32 bit ABIs too
add_compile_definitions(_FILE_OFFSET_BITS=64)

if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    add_compile_options(
        -Wall -Wextra -Wpedantic -Wshadow
        -Wno-unused-parameter
        -Wno-gnu-zero-variadic-macro-arguments
        -fstack-protector-strong
        -DVINE_DEBUG=1
    )
else()
    add_compile_options(
        -Wall -Wextra
        -Wno-unused-parameter
        -O2
        -fstack-protector-strong
    )
endif()

if(ANDROID_PLATFORM_LEVEL LESS 26)
    message(FATAL_ERROR
        "Wayondroid requires Android API 26+ (minSdk=26). "
        "Current ANDROID_PLATFORM_LEVEL=${ANDROID_PLATFORM_LEVEL}")
endif()

find_library(log-lib log)
find_library(android-lib android)
find_library(z-lib z)

# Engine, helper protocol and display reader, the host tests build the same sources (tests/native/run_tests.sh)
add_library(vine_core STATIC
    utils/vine_utils.cpp
    bridge/vine_bridge.cpp
    container/boot_props.cpp
    container/guest_exec.cpp
    container/loop_mount.cpp
    container/namespace_manager.cpp
    container/net_setup.cpp
    container/ramdisk.cpp
    container/sparse_image.cpp
    diagnostics/host_probe.cpp
    diagnostics/namespace_probe.cpp
    display/pixel_convert.cpp
    display/vinefb_reader.cpp
    display/wayland/input_lines.cpp
    helper/agent_link.cpp
    helper/helper_server.cpp
    helper/line_server.cpp
    helper/rootless_server.cpp
    qemu_bridge/qemu_launcher.cpp
    rootless/erofs_extract.c
    rootless/ext4_extract.c
    rootless/apex_flatten.cpp
    rootless/linkerconfig_gen.cpp
    rootless/rootless_instance.cpp
    rootless/rootless_patchpacks.cpp
    rootless/rootless_prep.cpp
    rootless/rootless_profile.cpp
)
target_include_directories(vine_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(vine_core PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../../../tawcroot/include)
target_link_libraries(vine_core PUBLIC ${log-lib} ${z-lib})

# Loaded into the app process: device probing and putting guest frames on a Surface
add_library(vine_runtime SHARED
    vine_runtime.cpp
    display/display_bridge.cpp
    display/gpu_presenter.cpp
)
target_link_libraries(vine_runtime PRIVATE vine_core ${android-lib} nativewindow dl)
target_link_options(vine_runtime PRIVATE -Wl,-z,max-page-size=16384)

# Run as root via su (or as the app for the rootless engine), named lib*.so so Android extracts it to the native library directory
add_executable(vine_helper helper/helper_main.cpp)
target_link_libraries(vine_helper PRIVATE vine_core)
target_link_options(vine_helper PRIVATE -pie -Wl,-z,max-page-size=16384)
set_target_properties(vine_helper PROPERTIES PREFIX "lib" SUFFIX ".so" OUTPUT_NAME "vine_helper")
if(CMAKE_LIBRARY_OUTPUT_DIRECTORY)
    # Gradle only packages what lands next to the libraries
    set_target_properties(vine_helper PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_LIBRARY_OUTPUT_DIRECTORY}")
endif()

# Host-side Camera2 bridge executable: guest camera HAL connects over vine_bridge
add_executable(vine_camera camera/vine_camera_main.cpp)
target_link_libraries(vine_camera PRIVATE vine_core camera2ndk mediandk ${android-lib} ${log-lib})
target_link_options(vine_camera PRIVATE -pie -Wl,-z,max-page-size=16384)
set_target_properties(vine_camera PROPERTIES PREFIX "lib" SUFFIX ".so" OUTPUT_NAME "vine_camera")
if(CMAKE_LIBRARY_OUTPUT_DIRECTORY)
    set_target_properties(vine_camera PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_LIBRARY_OUTPUT_DIRECTORY}")
endif()

# Rootless guest display: Waydroid's hwcomposer connects to it, frames go to vinefb
add_executable(vine_wl
    display/wayland/vine_wl_main.cpp
    display/wayland/wl_server.cpp
    display/wayland/vinefb_sink.cpp
    display/wayland/input_lines.cpp
)
target_include_directories(vine_wl PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../../../rom/hwc)
target_link_options(vine_wl PRIVATE -pie -static-libstdc++ -Wl,-z,max-page-size=16384)

# Copied into the guest as its lmkd: keeps the guest's cached apps in check
add_executable(vine_lmkd rootless/vine_lmkd.c)
target_link_options(vine_lmkd PRIVATE -static -Wl,-z,max-page-size=16384)

# Copied into the guest as its iptables: netd's iptables-restore and
# ip6tables-restore are symlinks to the multi-call binary, and the real one
# can never get CAP_NET_ADMIN under tawcroot's fake capabilities
add_executable(vine_iptables rootless/iptables_shim.c)
target_link_options(vine_iptables PRIVATE -static -Wl,-z,max-page-size=16384)

# Copied into the guest: mirrors the host hardware bridge state files in
# /run/user/1000 (telephony.json) into the properties TelephonyManager reads
add_executable(vine_host_bridge rootless/vine_host_bridge.c)
target_link_options(vine_host_bridge PRIVATE -static -Wl,-z,max-page-size=16384)

# Rootless guest audio: Waydroid's audio HAL connects to it, AAudio plays and records
add_executable(vine_pulse
    audio/pulse/vine_pulse_main.cpp
    audio/pulse/pa_server.cpp
    audio/pulse/pa_wire.cpp
    audio/pulse/aaudio_backend.cpp
)
target_link_libraries(vine_pulse PRIVATE aaudio)
target_link_options(vine_pulse PRIVATE -pie -static-libstdc++ -Wl,-z,max-page-size=16384)

# Copied into the guest as its audio HAL service on hosts without AArch32 (the image's is 32-bit only)
add_executable(vine_hal_service rootless/hal_service.cpp)
target_link_libraries(vine_hal_service PRIVATE dl)
target_link_options(vine_hal_service PRIVATE -pie -static-libstdc++ -Wl,-z,max-page-size=16384)

# Copied into the guest as gralloc.vine: gralloc.default with padded buffer heights
add_library(vine_gralloc SHARED rootless/gralloc_shim.c rootless/gralloc_gpu.c)
target_compile_options(vine_gralloc PRIVATE -fvisibility=hidden)
target_link_libraries(vine_gralloc PRIVATE dl)
target_link_options(vine_gralloc PRIVATE -Wl,-z,max-page-size=16384)

# Copied into the guest as android.hardware.graphics.mapper@4.0-impl.so:
# passthrough IMapper@4.0 shim wrapping gralloc0 (gralloc.vine / gralloc.default).
if(CMAKE_ANDROID_ARCH_ABI STREQUAL "arm64-v8a")
    # Soname-only placeholder libs so libvine_mapper4.so records NEEDED libutils.so / libcutils.so.
    # The shim's undefined android::RefBase and native_handle_* symbols are resolved from the
    # guest vendor's copies of those libraries at dlopen time (same as stock mapper4-impl libs).
    add_library(vine_stub_utils SHARED rootless/mapper4_stub.c)
    set_target_properties(vine_stub_utils PROPERTIES OUTPUT_NAME "utils")
    add_library(vine_stub_cutils SHARED rootless/mapper4_stub.c)
    set_target_properties(vine_stub_cutils PROPERTIES OUTPUT_NAME "cutils")

    add_library(vine_mapper4 SHARED rootless/mapper4_shim.cpp)
    target_compile_options(vine_mapper4 PRIVATE -std=c++17 -fno-exceptions -fno-rtti -fvisibility=hidden)
    target_link_libraries(vine_mapper4 PRIVATE log dl vine_stub_utils vine_stub_cutils)
    target_link_options(vine_mapper4 PRIVATE -Wl,--no-as-needed -Wl,-z,max-page-size=16384 -Wl,--unresolved-symbols=ignore-all)
endif()

# Preloaded into the guest's vold: emulated storage without FUSE
add_library(vine_vold_shim SHARED rootless/vold_fuse_shim.c)
target_compile_options(vine_vold_shim PRIVATE -fvisibility=hidden)
target_link_libraries(vine_vold_shim PRIVATE dl)
target_link_options(vine_vold_shim PRIVATE -Wl,-z,max-page-size=16384)

# Replaces OEM libcryptfs_hw.so when its QTI vendor dependency is absent
add_library(vine_cryptfs_stub SHARED rootless/vold_cryptfs_stub.c)
set_target_properties(vine_cryptfs_stub PROPERTIES OUTPUT_NAME "cryptfs_hw")
target_link_options(vine_cryptfs_stub PRIVATE -Wl,-z,max-page-size=16384)

# Copied into the guest as vendor.waydroid.power-service: minimal AIDL
# android.hardware.power.IPower/default (Android 16 GSIs' HintManagerService
# requires the AIDL power HAL; the Waydroid arm64 vendor only has HIDL
# power@1.0). The generated AIDL stubs target API 30; the binary only ever
# runs inside the guest (Android 16), never in the host app.
if(CMAKE_ANDROID_ARCH_ABI STREQUAL "arm64-v8a")
    file(GLOB VINE_POWER_HAL_AIDL
        ${CMAKE_CURRENT_SOURCE_DIR}/power_hal/aidl_gen/android/hardware/power/*.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/power_hal/aidl_gen/android/hardware/common/*.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/power_hal/aidl_gen/android/hardware/common/fmq/*.cpp)
    add_executable(vine_power_hal
        power_hal/power_hal_main.cpp
        ${VINE_POWER_HAL_AIDL}
    )
    target_include_directories(vine_power_hal PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/power_hal
        ${CMAKE_CURRENT_SOURCE_DIR}/power_hal/android
        ${CMAKE_CURRENT_SOURCE_DIR}/power_hal/aidl_gen)
    target_compile_options(vine_power_hal PRIVATE --target=aarch64-linux-android30)
    target_link_libraries(vine_power_hal PRIVATE binder_ndk log)
    target_link_options(vine_power_hal PRIVATE --target=aarch64-linux-android30
        -pie -static-libstdc++ -Wl,-z,max-page-size=16384 -Wl,--unresolved-symbols=ignore-all)
    add_executable(vine_apex_service
        apex_service/apex_service_main.cpp
    )
    target_include_directories(vine_apex_service PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/power_hal)
    target_compile_options(vine_apex_service PRIVATE --target=aarch64-linux-android30)
    target_link_libraries(vine_apex_service PRIVATE binder_ndk log)
    target_link_options(vine_apex_service PRIVATE --target=aarch64-linux-android30
        -pie -static-libstdc++ -Wl,-z,max-page-size=16384 -Wl,--unresolved-symbols=ignore-all)
    # Copied into the guest as vendor.vine.graphics.allocator-service: AIDL
    # android.hardware.graphics.allocator.IAllocator/default (V2) backed by
    # gralloc0 (gralloc.vine.so / gralloc.default.so).
    file(GLOB VINE_ALLOCATOR_HAL_AIDL
        ${CMAKE_CURRENT_SOURCE_DIR}/allocator_hal/aidl_gen/src/android/hardware/graphics/allocator/*.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/allocator_hal/aidl_gen/src/android/hardware/graphics/common/*.cpp)
    add_executable(vine_allocator_hal
        allocator_hal/allocator_hal_main.cpp
        power_hal/aidl_gen/android/hardware/common/NativeHandle.cpp
        ${VINE_ALLOCATOR_HAL_AIDL}
    )
    target_include_directories(vine_allocator_hal PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/allocator_hal/aidl_gen/inc
        ${CMAKE_CURRENT_SOURCE_DIR}/power_hal
        ${CMAKE_CURRENT_SOURCE_DIR}/power_hal/android
        ${CMAKE_CURRENT_SOURCE_DIR}/power_hal/aidl_gen)
    target_compile_options(vine_allocator_hal PRIVATE --target=aarch64-linux-android30)
    target_link_libraries(vine_allocator_hal PRIVATE binder_ndk log dl)
    target_link_options(vine_allocator_hal PRIVATE --target=aarch64-linux-android30
        -pie -static-libstdc++ -Wl,-z,max-page-size=16384 -Wl,--unresolved-symbols=ignore-all)
    # Copied into the guest as vendor.vine.camera.provider-service: AIDL
    # android.hardware.camera.provider.ICameraProvider/internal/0 bridged to
    # libvine_camera.so over vine_bridge (/run/user/1000/vine_camera.sock).
    add_executable(vine_camera_provider
        camera_hal/camera_provider_main.cpp
        camera_hal/camera_metadata_builder.cpp
        camera_hal/buffer_copy.cpp
        camera_hal/torch_control.cpp
        camera_hal/vine_camera_client.cpp
        bridge/vine_bridge.cpp)
    target_include_directories(vine_camera_provider PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/power_hal
        ${CMAKE_CURRENT_SOURCE_DIR}/power_hal/android
        ${CMAKE_CURRENT_SOURCE_DIR}/camera_hal)
    target_compile_options(vine_camera_provider PRIVATE --target=aarch64-linux-android30)
    target_link_libraries(vine_camera_provider PRIVATE binder_ndk log)
    target_link_options(vine_camera_provider PRIVATE --target=aarch64-linux-android30
        -pie -static-libstdc++ -Wl,-z,max-page-size=16384 -Wl,--unresolved-symbols=ignore-all)
    # Copied into the guest as vendor.vine.sensors-service: AIDL
    # android.hardware.sensors.ISensors/default reading host
    # /run/user/1000/sensors.json. Links without ignore-all: libbinder_ndk
    # symbols the NDK stubs lack are looked up with dlsym.
    add_executable(vine_sensors_hal
        sensors_hal/sensors_hal_main.cpp
        sensors_hal/sensor_engine.cpp
        sensors_hal/sensors_json_parser.cpp
        power_hal/aidl_gen/android/hardware/common/NativeHandle.cpp
        power_hal/aidl_gen/android/hardware/common/fmq/GrantorDescriptor.cpp)
    target_include_directories(vine_sensors_hal PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/power_hal
        ${CMAKE_CURRENT_SOURCE_DIR}/power_hal/android
        ${CMAKE_CURRENT_SOURCE_DIR}/power_hal/aidl_gen
        ${CMAKE_CURRENT_SOURCE_DIR}/sensors_hal)
    target_compile_options(vine_sensors_hal PRIVATE --target=aarch64-linux-android30)
    target_link_libraries(vine_sensors_hal PRIVATE binder_ndk log dl)
    target_link_options(vine_sensors_hal PRIVATE --target=aarch64-linux-android30
        -pie -static-libstdc++ -Wl,-z,max-page-size=16384 -Wl,--unresolved-symbols=ignore-all)
    # Copied into the guest as vendor.vine.radio-service: the AIDL
    # android.hardware.radio.* HALs (V5) for slot1, answering getImei from
    # persist.vine.imei and turning dial() into /run/user/1000/dial.req.
    file(GLOB_RECURSE VINE_RADIO_HAL_AIDL
        ${CMAKE_CURRENT_SOURCE_DIR}/radio_hal/aidl_gen/src/*.cpp)
    add_library(vine_radio_hal_impl STATIC EXCLUDE_FROM_ALL
        radio_hal/radio_hal.cpp
        radio_hal/radio_state.cpp
        ${VINE_RADIO_HAL_AIDL})
    add_executable(vine_radio_hal radio_hal/radio_hal_main.cpp)
    # On-device test, built only on request: see radio_hal_test.cpp.
    add_executable(vine_radio_hal_test EXCLUDE_FROM_ALL radio_hal/radio_hal_test.cpp)
    target_include_directories(vine_radio_hal_impl PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/radio_hal/aidl_gen/inc
        ${CMAKE_CURRENT_SOURCE_DIR}/radio_hal
        ${CMAKE_CURRENT_SOURCE_DIR}/power_hal
        ${CMAKE_CURRENT_SOURCE_DIR}/power_hal/android)
    # BINDER_STABILITY_SUPPORT makes the generated code mark the binders VINTF.
    target_compile_definitions(vine_radio_hal_impl PUBLIC BINDER_STABILITY_SUPPORT)
    target_compile_options(vine_radio_hal_impl PUBLIC --target=aarch64-linux-android30
        -Wno-deprecated-declarations)
    target_link_libraries(vine_radio_hal_impl PUBLIC binder_ndk log)
    set_target_properties(vine_radio_hal_impl vine_radio_hal vine_radio_hal_test
        PROPERTIES CXX_STANDARD 20)
    foreach(tool vine_radio_hal vine_radio_hal_test)
        target_link_libraries(${tool} PRIVATE vine_radio_hal_impl)
        target_link_options(${tool} PRIVATE --target=aarch64-linux-android30
            -pie -static-libstdc++ -Wl,-z,max-page-size=16384 -Wl,--unresolved-symbols=ignore-all)
    endforeach()
endif()

set(VINE_GUEST_TOOLS vine_wl vine_lmkd vine_pulse vine_hal_service vine_iptables vine_host_bridge)
if(TARGET vine_power_hal)
    list(APPEND VINE_GUEST_TOOLS vine_power_hal)
if(TARGET vine_apex_service)
    list(APPEND VINE_GUEST_TOOLS vine_apex_service)
endif()
if(TARGET vine_allocator_hal)
    list(APPEND VINE_GUEST_TOOLS vine_allocator_hal)
endif()
if(TARGET vine_camera_provider)
    list(APPEND VINE_GUEST_TOOLS vine_camera_provider)
endif()
endif()
if(TARGET vine_sensors_hal)
    list(APPEND VINE_GUEST_TOOLS vine_sensors_hal)
endif()
if(TARGET vine_radio_hal)
    list(APPEND VINE_GUEST_TOOLS vine_radio_hal)
endif()
foreach(tool ${VINE_GUEST_TOOLS})
    set_target_properties(${tool} PROPERTIES PREFIX "lib" SUFFIX ".so" OUTPUT_NAME "${tool}")
    if(CMAKE_LIBRARY_OUTPUT_DIRECTORY)
        set_target_properties(${tool} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_LIBRARY_OUTPUT_DIRECTORY}")
    endif()
endforeach()

if(CMAKE_ANDROID_ARCH_ABI STREQUAL "arm64-v8a")
    target_compile_definitions(vine_core PUBLIC VINE_HOST_ARM64=1)
elseif(CMAKE_ANDROID_ARCH_ABI STREQUAL "armeabi-v7a")
    target_compile_definitions(vine_core PUBLIC VINE_HOST_ARM32=1)
elseif(CMAKE_ANDROID_ARCH_ABI STREQUAL "x86_64")
    target_compile_definitions(vine_core PUBLIC VINE_HOST_X86_64=1)
elseif(CMAKE_ANDROID_ARCH_ABI STREQUAL "x86")
    target_compile_definitions(vine_core PUBLIC VINE_HOST_X86=1)
endif()

message(STATUS "Wayondroid native: ABI=${CMAKE_ANDROID_ARCH_ABI} API=${ANDROID_PLATFORM_LEVEL} BUILD=${CMAKE_BUILD_TYPE}")
