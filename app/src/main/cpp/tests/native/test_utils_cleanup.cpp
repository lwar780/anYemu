// Host regression tests for remove_recursive / clear_directory in utils/vine_utils.cpp.
// No root needed. Run as root and the permission cases pass trivially, so the
// baseline-red check is only meaningful as a non-root user.
#include "utils/vine_utils.h"

#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <string>

using vine::remove_recursive;
using vine::clear_directory;

namespace {

int g_checks = 0;
int g_failed = 0;

#define CHECK(cond)                                                       \
    do {                                                                  \
        ++g_checks;                                                       \
        if (!(cond)) {                                                    \
            ++g_failed;                                                   \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        }                                                                 \
    } while (0)

std::string g_root;

bool make_file(const std::string& path, const char* text) {
    FILE* f = std::fopen(path.c_str(), "w");
    if (!f) return false;
    std::fputs(text, f);
    std::fclose(f);
    return true;
}

bool exists(const std::string& path) {
    struct stat st{};
    return lstat(path.c_str(), &st) == 0;
}

// Builds <g_root>/<name>/{file, sub/inner} and then sets the dir's mode.
// The children are created first, while the dir is still writable.
std::string make_populated_dir(const std::string& name, mode_t mode) {
    const std::string dir = g_root + "/" + name;
    mkdir(dir.c_str(), 0755);
    make_file(dir + "/file", "x");
    mkdir((dir + "/sub").c_str(), 0755);
    make_file(dir + "/sub/inner", "y");
    chmod(dir.c_str(), mode);
    return dir;
}

// Restore a tree's modes so the test can clean up even if a check failed.
void force_cleanup() {
    for (const char* name : {"ro0555", "wx0311", "none0000", "clear0311"})
        (void)chmod((g_root + "/" + name).c_str(), 0700);
    (void)remove_recursive(g_root);
}

void test_read_only_dir_0555() {
    const std::string dir = make_populated_dir("ro0555", 0555);
    CHECK(remove_recursive(dir));
    CHECK(!exists(dir));
}

// Owner has no read bit: opendir fails unless the fix adds S_IRUSR.
void test_write_exec_only_dir_0311() {
    const std::string dir = make_populated_dir("wx0311", 0311);
    CHECK(remove_recursive(dir));
    CHECK(!exists(dir));
}

// No permission bits at all: the fix must restore rwx before listing.
void test_no_perm_dir_0000() {
    const std::string dir = make_populated_dir("none0000", 0000);
    CHECK(remove_recursive(dir));
    CHECK(!exists(dir));
}

void test_clear_directory_keeps_root() {
    const std::string dir = make_populated_dir("clear0311", 0311);
    CHECK(clear_directory(dir));
    CHECK(exists(dir));
    CHECK(!exists(dir + "/file"));
    CHECK(!exists(dir + "/sub"));
}

void test_symlink_to_external_survives() {
    const std::string outside = g_root + "/outside";
    mkdir(outside.c_str(), 0755);
    make_file(outside + "/keep", "keep");

    const std::string dir = g_root + "/linked";
    mkdir(dir.c_str(), 0755);
    CHECK(symlink((outside).c_str(), (dir + "/link").c_str()) == 0);

    CHECK(remove_recursive(dir));
    CHECK(!exists(dir));
    CHECK(exists(outside + "/keep"));
}

void test_nonexistent_is_success() {
    CHECK(remove_recursive(g_root + "/does-not-exist"));
}

} // namespace

int main() {
    if (geteuid() == 0)
        std::fprintf(stderr, "WARNING: root masks permission regressions; rerun as non-root\n");
    char tmpl[] = "/tmp/vine_utils_cleanup_XXXXXX";
    char* created = mkdtemp(tmpl);
    if (!created) {
        std::perror("mkdtemp");
        return 1;
    }
    g_root = created;

    test_read_only_dir_0555();
    test_write_exec_only_dir_0311();
    test_no_perm_dir_0000();
    test_clear_directory_keeps_root();
    test_symlink_to_external_survives();
    test_nonexistent_is_success();

    force_cleanup();

    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
