// Regression tests for write_file_atomic (utils/vine_utils.cpp). Host-runnable.
#include "../../utils/vine_utils.h"

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>

#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using vine::write_file_atomic;
namespace fs = std::filesystem;
static int failures = 0;

#define CHECK(cond, msg)                                                          \
    do {                                                                          \
        if (!(cond)) {                                                            \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, msg);   \
            failures++;                                                           \
        }                                                                         \
    } while (0)

static std::string read_all(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

static void write_raw(const std::string& p, const std::string& s) {
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f << s;
}

static bool has_tmp_leftovers(const std::string& dir) {
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(dir, ec)) {
        if (e.path().filename().string().find(".tmp") != std::string::npos) return true;
    }
    return ec ? true : false;
}

static std::string make_dir() {
    char tmpl[] = "/tmp/vine-atomic-XXXXXX";
    char* d = mkdtemp(tmpl);
    return d ? std::string(d) : std::string();
}

// 1. Deterministic: a pre-planted symlink at the old PID-based temp name must
//    not redirect the write into a sentinel file.
static void test_symlink_tmp_does_not_clobber_sentinel(const std::string& root) {
    std::string dir = root + "/symlink";
    fs::create_directories(dir);
    std::string sentinel = dir + "/sentinel";
    write_raw(sentinel, "SENTINEL");
    std::string dest = dir + "/out.prop";
    std::string old_tmp = dest + ".tmp." + std::to_string((long)getpid());
    CHECK(symlink(sentinel.c_str(), old_tmp.c_str()) == 0, "plant symlink");

    bool ok = write_file_atomic(dest, "payload", 0600);
    CHECK(ok, "write_file_atomic should succeed with a planted temp symlink");
    CHECK(read_all(sentinel) == "SENTINEL", "sentinel must not be clobbered via symlink");
    CHECK(read_all(dest) == "payload", "dest must contain payload");
}

// 2. Concurrent writers to one path: every call succeeds, the final file is
//    exactly one complete payload with the requested mode, no temp leftovers.
static void test_threaded_same_path_writers(const std::string& root) {
    std::string dir = root + "/threads";
    fs::create_directories(dir);
    std::string dest = dir + "/shared.prop";
    const int kThreads = 8, kIters = 40;
    const size_t kSize = 64 * 1024;
    std::vector<int> failed(kThreads, 0);
    std::vector<std::thread> ts;
    for (int t = 0; t < kThreads; t++) {
        ts.emplace_back([&, t] {
            std::string payload(kSize, static_cast<char>('a' + t));
            for (int i = 0; i < kIters; i++) {
                if (!write_file_atomic(dest, payload, 0640)) failed[t]++;
            }
        });
    }
    for (auto& th : ts) th.join();

    int total_failed = 0;
    for (int f : failed) total_failed += f;
    CHECK(total_failed == 0, "every concurrent write_file_atomic call must succeed");

    std::string bytes = read_all(dest);
    CHECK(bytes.size() == kSize, "final file must be one complete payload");
    bool uniform = !bytes.empty();
    for (char c : bytes) {
        if (c != bytes[0]) { uniform = false; break; }
    }
    CHECK(uniform, "final file must not interleave payloads");
    struct stat st{};
    CHECK(stat(dest.c_str(), &st) == 0, "stat dest");
    CHECK((st.st_mode & 0777) == 0640, "mode must be 0640");
    CHECK(!has_tmp_leftovers(dir), "no temp files may remain after success");
}

// 3. A failed rename preserves the destination and removes the temp file.
static void test_failed_rename_preserves_dest_and_cleans_tmp(const std::string& root) {
    std::string dir = root + "/rename";
    fs::create_directories(dir);
    std::string dest = dir + "/isdir";
    fs::create_directories(dest);
    write_raw(dest + "/child", "keep");

    bool ok = write_file_atomic(dest, "payload", 0600);
    CHECK(!ok, "rename onto a directory must fail");
    struct stat st{};
    CHECK(stat(dest.c_str(), &st) == 0 && S_ISDIR(st.st_mode), "dest directory must be preserved");
    CHECK(read_all(dest + "/child") == "keep", "dest child must be preserved");
    CHECK(!has_tmp_leftovers(dir), "temp file must be removed on failure");
}

int main() {
    std::string root = make_dir();
    if (root.empty()) {
        std::fprintf(stderr, "mkdtemp failed\n");
        return 1;
    }
    const mode_t previous_umask = umask(0077);
    test_symlink_tmp_does_not_clobber_sentinel(root);
    test_threaded_same_path_writers(root);
    test_failed_rename_preserves_dest_and_cleans_tmp(root);
    umask(previous_umask);
    std::error_code ec;
    fs::remove_all(root, ec);
    if (failures) {
        std::fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    std::printf("utils atomic: all checks passed\n");
    return 0;
}
