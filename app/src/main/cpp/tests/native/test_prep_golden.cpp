#include <sys/stat.h>
#include <unistd.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

// Include rootless_prep.cpp in this translation unit so internal-linkage
// helpers inside its anonymous namespace (drop_keychords,
// drop_manifest_hal_fqnames) can be exercised directly without editing
// rootless_prep.cpp.
#include "rootless/rootless_prep.cpp"

namespace {

int g_failures = 0;

#define CHECK(cond)                                                                      \
    do {                                                                                 \
        if (!(cond)) {                                                                   \
            std::fprintf(stderr, "CHECK failed at %s:%d: %s\n", __FILE__, __LINE__,      \
                         #cond);                                                         \
            ++local_failures;                                                            \
            ++g_failures;                                                                \
        }                                                                                \
    } while (0)

void put_u32(std::string& buf, size_t off, uint32_t v) {
    std::memcpy(&buf[off], &v, sizeof(v));
}

uint32_t get_u32(const std::string& buf, size_t off) {
    uint32_t v = 0;
    std::memcpy(&v, &buf[off], sizeof(v));
    return v;
}

bool write_bytes(const std::string& path, const std::string& data) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    return static_cast<bool>(out);
}

std::string read_bytes(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

bool mkdir_p(const std::string& path) {
    std::string cur;
    for (size_t i = 0; i < path.size(); ++i) {
        cur.push_back(path[i]);
        if (path[i] == '/' || i + 1 == path.size()) {
            if (cur == "/") continue;
            if (mkdir(cur.c_str(), 0755) != 0 && errno != EEXIST) return false;
        }
    }
    return true;
}

bool test_patch_hwcomposer_null_handle(const std::string& tmp) {
    int local_failures = 0;
    const std::string path = tmp + "/hwcomposer_null.so";

    constexpr size_t kCaveOff = 0x10;
    constexpr size_t kMatchOff = 0x40;
    constexpr size_t kEpiOff = kMatchOff + 0x158;
    constexpr size_t kSize = 0x200;

    std::string blob(kSize, '\0');

    // (b) 16-byte cave before match: 3x nop (0xd503201f) + ret (0xd65f03c0)
    put_u32(blob, kCaveOff + 0, 0xd503201fu);
    put_u32(blob, kCaveOff + 4, 0xd503201fu);
    put_u32(blob, kCaveOff + 8, 0xd503201fu);
    put_u32(blob, kCaveOff + 12, 0xd65f03c0u);

    // (a) match sequence at kMatchOff:
    //     mov x21, x2; mov x20, x1; stur filler; bl; movi v0.2d; ldrsw x8, [x21, #8]
    const unsigned char pat[8] = {0xf5, 0x03, 0x02, 0xaa, 0xf4, 0x03, 0x01, 0xaa};
    std::memcpy(&blob[kMatchOff], pat, sizeof(pat));
    put_u32(blob, kMatchOff + 8, 0xf81f83a8u);   // stur x8, [x29, #-8] filler
    put_u32(blob, kMatchOff + 12, 0x94000001u);  // bl
    put_u32(blob, kMatchOff + 16, 0x6f00e400u);  // movi v0.2d, #0
    const unsigned char ldrsw[4] = {0xa8, 0x0a, 0x80, 0xb9};
    std::memcpy(&blob[kMatchOff + 20], ldrsw, sizeof(ldrsw));

    // (c) epilogue at match_off + 0x158: 0xa9484ff4 (LE: f4 4f 48 a9)
    put_u32(blob, kEpiOff, 0xa9484ff4u);

    CHECK(write_bytes(path, blob));
    CHECK(vine::rootless::patch_hwcomposer_null_handle(path));

    const std::string patched = read_bytes(path);
    CHECK(patched.size() == blob.size());

    const int64_t cbz_imm =
        (static_cast<int64_t>(kCaveOff) - static_cast<int64_t>(kMatchOff + 20)) / 4;
    const uint32_t expected_cbz =
        0xb4000000u | ((static_cast<uint32_t>(cbz_imm) & 0x7ffffu) << 5) | 21u;
    CHECK(get_u32(patched, kMatchOff + 20) == expected_cbz);

    CHECK(get_u32(patched, kCaveOff) == 0xf90002ffu);

    const int64_t b_imm =
        (static_cast<int64_t>(kEpiOff) - static_cast<int64_t>(kCaveOff + 4)) / 4;
    const uint32_t expected_b = 0x14000000u | (static_cast<uint32_t>(b_imm) & 0x03ffffffu);
    CHECK(get_u32(patched, kCaveOff + 4) == expected_b);

    // Calling a second time must return false and leave the file unchanged.
    CHECK(!vine::rootless::patch_hwcomposer_null_handle(path));
    CHECK(read_bytes(path) == patched);

    return local_failures == 0;
}

bool test_patch_hwcomposer_threadpool(const std::string& tmp) {
    int local_failures = 0;

    const unsigned char seq[8] = {0x20, 0x00, 0x80, 0x52, 0x21, 0x00, 0x80, 0x52};
    const unsigned char expected[4] = {0x80, 0x00, 0x80, 0x52};

    // Single match -> patched.
    {
        const std::string path = tmp + "/hwcomposer_tp_one.so";
        std::string blob(0x40, '\0');
        constexpr size_t kHit = 0x10;
        std::memcpy(&blob[kHit], seq, sizeof(seq));
        put_u32(blob, kHit + 8, 0x94000000u);

        CHECK(write_bytes(path, blob));
        CHECK(vine::rootless::patch_hwcomposer_threadpool(path));

        const std::string patched = read_bytes(path);
        CHECK(std::memcmp(&patched[kHit], expected, sizeof(expected)) == 0);
    }

    // Two matches -> returns false and leaves file unchanged.
    {
        const std::string path = tmp + "/hwcomposer_tp_two.so";
        std::string blob(0x60, '\0');
        std::memcpy(&blob[0x10], seq, sizeof(seq));
        put_u32(blob, 0x18, 0x94000000u);
        std::memcpy(&blob[0x30], seq, sizeof(seq));
        put_u32(blob, 0x38, 0x94000000u);

        CHECK(write_bytes(path, blob));
        CHECK(!vine::rootless::patch_hwcomposer_threadpool(path));
        CHECK(read_bytes(path) == blob);
    }

    return local_failures == 0;
}

bool test_drop_keychords(const std::string& tmp) {
    int local_failures = 0;
    const std::string root = tmp + "/rootfs";
    const std::string init_dir = root + "/system/etc/init";
    const std::string rc_path = init_dir + "/dumpstate.rc";

    CHECK(mkdir_p(init_dir));
    CHECK(write_bytes(rc_path, "service foo /x\n    keycodes 114 115 116\n"));

    std::string err;
    CHECK(vine::rootless::drop_keychords(root, &err));

    const std::string after = read_bytes(rc_path);
    CHECK(after.find("keycodes") == std::string::npos);
    CHECK(after.find("service foo") != std::string::npos);

    return local_failures == 0;
}

bool test_drop_manifest_hal_fqnames() {
    int local_failures = 0;
    const std::string xml =
        "<manifest>\n"
        "<hal format=\"hidl\">\n"
        "    <name>android.hardware.graphics.allocator</name>\n"
        "    <fqname>@2.0::IAllocator/default</fqname>\n"
        "    <fqname>@4.0::IAllocator/default</fqname>\n"
        "</hal>\n"
        "</manifest>\n";

    const std::string out = vine::rootless::drop_manifest_hal_fqnames(
        xml, "android.hardware.graphics.allocator", {"@3.0::", "@4.0::"});

    CHECK(out.find("@2.0::IAllocator/default") != std::string::npos);
    CHECK(out.find("@4.0::IAllocator/default") == std::string::npos);

    return local_failures == 0;
}

bool test_props_64bit_only() {
    int local_failures = 0;
    const std::string in =
        "ro.product.cpu.abilist=arm64-v8a,armeabi-v7a\n"
        "ro.zygote=zygote64_32\n";
    const std::string out = vine::rootless::props_64bit_only(in);
    CHECK(out ==
          "ro.product.cpu.abilist=arm64-v8a\n"
          "ro.zygote=zygote64\n");

    return local_failures == 0;
}

bool test_provide_samsung_audio_effects_config(const std::string& tmp) {
    int local_failures = 0;
    std::string err;
    const std::string src_xml =
        "<audio_effects_conf version=\"2.0\">\n"
        "  <libraries>\n"
        "    <library name=\"bundle\" path=\"libbundlewrapper.so\"/>\n"
        "  </libraries>\n"
        "</audio_effects_conf>\n";

    // Non-Samsung ROM without libeffectsconfig.so: does nothing.
    {
        const std::string R = tmp + "/sec_missing_lib";
        CHECK(mkdir_p(R + "/vendor/etc"));
        CHECK(write_bytes(R + "/vendor/etc/audio_effects.xml", src_xml));
        CHECK(vine::rootless::provide_samsung_audio_effects_config(R, &err));
        CHECK(access((R + "/vendor/etc/audio_effects_sec.xml").c_str(), F_OK) != 0);
    }

    // Non-Samsung ROM whose libeffectsconfig.so does not name audio_effects_sec.xml: does nothing.
    {
        const std::string R = tmp + "/sec_other_rom";
        CHECK(mkdir_p(R + "/system/lib64"));
        CHECK(mkdir_p(R + "/vendor/etc"));
        CHECK(write_bytes(R + "/system/lib64/libeffectsconfig.so", "audio_effects.xml"));
        CHECK(write_bytes(R + "/vendor/etc/audio_effects.xml", src_xml));
        CHECK(vine::rootless::provide_samsung_audio_effects_config(R, &err));
        CHECK(access((R + "/vendor/etc/audio_effects_sec.xml").c_str(), F_OK) != 0);
    }

    // Samsung ROM with no audio_effects_sec.xml: creates /vendor/etc/audio_effects_sec.xml.
    {
        const std::string R = tmp + "/sec_create";
        CHECK(mkdir_p(R + "/system/lib64"));
        CHECK(mkdir_p(R + "/vendor/etc"));
        CHECK(write_bytes(R + "/system/lib64/libeffectsconfig.so", "audio_effects_sec.xml"));
        CHECK(write_bytes(R + "/vendor/etc/audio_effects.xml", src_xml));
        CHECK(vine::rootless::provide_samsung_audio_effects_config(R, &err));
        CHECK(read_bytes(R + "/vendor/etc/audio_effects_sec.xml") == src_xml);
    }

    // Samsung ROM where audio_effects_sec.xml already exists in /odm/etc: does not create a copy.
    {
        const std::string R = tmp + "/sec_existing_odm";
        CHECK(mkdir_p(R + "/system/lib64"));
        CHECK(mkdir_p(R + "/vendor/etc"));
        CHECK(mkdir_p(R + "/odm/etc"));
        CHECK(write_bytes(R + "/system/lib64/libeffectsconfig.so", "audio_effects_sec.xml"));
        CHECK(write_bytes(R + "/vendor/etc/audio_effects.xml", src_xml));
        CHECK(write_bytes(R + "/odm/etc/audio_effects_sec.xml", "<existing/>\n"));
        CHECK(vine::rootless::provide_samsung_audio_effects_config(R, &err));
        CHECK(read_bytes(R + "/odm/etc/audio_effects_sec.xml") == "<existing/>\n");
        CHECK(access((R + "/vendor/etc/audio_effects_sec.xml").c_str(), F_OK) != 0);
    }

    return local_failures == 0;
}

bool test_sanitize_audio_effects_config(const std::string& tmp) {
    int local_failures = 0;
    std::string err;
    const std::string R = tmp + "/sanitize_effects";
    CHECK(mkdir_p(R + "/vendor/etc"));
    CHECK(mkdir_p(R + "/vendor/lib64/soundfx"));
    CHECK(mkdir_p(R + "/system/lib64/soundfx"));
    CHECK(write_bytes(R + "/vendor/lib64/soundfx/libpresent_vendor.so", "so"));
    CHECK(write_bytes(R + "/system/lib64/soundfx/libpresent_sys.so", "so"));

    const std::string xml =
        "<audio_effects_conf version=\"2.0\">\n"
        "  <libraries>\n"
        "    <library name=\"present_vendor\" path=\"libpresent_vendor.so\"/>\n"
        "    <library name=\"missing_fx\" path=\"libmissing_fx.so\"/>\n"
        "    <library name=\"present_sys\" path=\"libpresent_sys.so\"/>\n"
        "  </libraries>\n"
        "  <effects>\n"
        "    <effect name=\"bassboost\" library=\"present_vendor\" uuid=\"0000\"/>\n"
        "  </effects>\n"
        "</audio_effects_conf>\n";
    const std::string sec_xml =
        "<audio_effects_conf version=\"2.0\">\n"
        "  <libraries>\n"
        "    <library name=\"present_vendor\" path=\"libpresent_vendor.so\"/>\n"
        "  </libraries>\n"
        "</audio_effects_conf>\n";

    CHECK(write_bytes(R + "/vendor/etc/audio_effects.xml", xml));
    CHECK(write_bytes(R + "/vendor/etc/audio_effects_sec.xml", sec_xml));
    CHECK(vine::rootless::sanitize_audio_effects_config(R, &err));

    const std::string after = read_bytes(R + "/vendor/etc/audio_effects.xml");
    CHECK(after.find("libpresent_vendor.so") != std::string::npos);
    CHECK(after.find("libpresent_sys.so") != std::string::npos);
    CHECK(after.find("libmissing_fx.so") == std::string::npos);
    CHECK(after.find("<effect name=\"bassboost\"") != std::string::npos);
    CHECK(read_bytes(R + "/vendor/etc/audio_effects_sec.xml") == sec_xml);

    return local_failures == 0;
}

void rm_rf(const std::string& path) {
    const std::string cmd = "rm -rf '" + path + "'";
    (void)std::system(cmd.c_str());
}

}  // namespace

int main() {
    char tmpl[] = "/tmp/vine_prep_golden_XXXXXX";
    char* created = mkdtemp(tmpl);
    if (!created) {
        std::perror("mkdtemp");
        return 1;
    }
    const std::string tmp(created);

    auto report = [](const char* name, bool ok) {
        std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    };

    report("patch_hwcomposer_null_handle", test_patch_hwcomposer_null_handle(tmp));
    report("patch_hwcomposer_threadpool", test_patch_hwcomposer_threadpool(tmp));
    report("drop_keychords", test_drop_keychords(tmp));
    report("drop_manifest_hal_fqnames", test_drop_manifest_hal_fqnames());
    report("props_64bit_only", test_props_64bit_only());
    report("provide_samsung_audio_effects_config",
           test_provide_samsung_audio_effects_config(tmp));
    report("sanitize_audio_effects_config", test_sanitize_audio_effects_config(tmp));

    rm_rf(tmp);
    std::printf("TOTAL failures=%d\n", g_failures);
    return g_failures == 0 ? 0 : 1;
}
