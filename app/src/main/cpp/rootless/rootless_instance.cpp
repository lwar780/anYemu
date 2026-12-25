#include "rootless_instance.h"
#include "rootless_profile.h"
#include "../utils/vine_utils.h"
#include "../display/vinefb.h"

#include <algorithm>
#include <cstdlib>
#include <map>
#include <sstream>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __ANDROID__
#include <sys/system_properties.h>
#endif
extern char** environ;

namespace vine::rootless {

namespace {

const char* const kStateNames[] = {"stopped", "booting", "running", "error", "paused"};
const int64_t kBinderdStartMs = 10000;

// Android's default PATH (init sets it, init.environ.rc does not)
const char* const kGuestPath =
    "/product/bin:/apex/com.android.runtime/bin:/apex/com.android.art/bin:/system_ext/bin:/system/bin:/system/xbin:"
    "/odm/bin:/vendor/bin:/vendor/xbin";

std::vector<char*> cstrings(const std::vector<std::string>& v) {
    std::vector<char*> out;
    for (const auto& s : v) out.push_back(const_cast<char*>(s.c_str()));
    out.push_back(nullptr);
    return out;
}

// Every fd but 0-2 and `keep`, for a forked child that is not about to exec
// (and before exec too: the helper's pipes must not leak into guests)
void close_other_fds(int keep = -1) {
    std::vector<int> fds;
    if (DIR* d = opendir("/proc/self/fd")) {
        while (dirent* e = readdir(d)) {
            const int fd = atoi(e->d_name);
            if (fd > 2 && fd != keep && fd != dirfd(d)) fds.push_back(fd);
        }
        closedir(d);
    }
    for (int fd : fds) close(fd);
}

// stdin from /dev/null, stdout and stderr to `out_fd`
void redirect_stdio(int out_fd) {
    const int null = open("/dev/null", O_RDWR | O_CLOEXEC);
    if (null >= 0) dup2(null, 0);
    if (out_fd >= 0) {
        dup2(out_fd, 1);
        dup2(out_fd, 2);
    }
}

int open_log(const std::string& path, bool truncate) {
    return open(path.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC | (truncate ? O_TRUNC : 0), 0644);
}

// A host process of the instance: dies with the helper
pid_t spawn(const std::vector<std::string>& argv, const std::string& cwd, const std::string& log_path) {
    const int log = open_log(log_path, true);
    const pid_t pid = fork();
    if (pid != 0) {
        if (log >= 0) close(log);
        return pid;
    }
    prctl(PR_SET_PDEATHSIG, SIGTERM);
    redirect_stdio(log);
    close_other_fds();
    if (chdir(cwd.c_str()) != 0) _exit(126);
    auto args = cstrings(argv);
    execve(args[0], args.data(), environ);
    fprintf(stderr, "exec %s: %s\n", args[0], strerror(errno));
    _exit(127);
}

pid_t parent_of(pid_t pid) {
    const auto stat = read_file_prefix("/proc/" + std::to_string(pid) + "/stat", 1024);
    if (!stat) return -1;
    const size_t close_paren = stat->rfind(')');
    if (close_paren == std::string::npos) return -1;
    int ppid = -1;
    char state = 0;
    return sscanf(stat->c_str() + close_paren + 1, " %c %d", &state, &ppid) == 2 ? ppid : -1;
}

std::vector<pid_t> all_pids() {
    std::vector<pid_t> pids;
    if (DIR* d = opendir("/proc")) {
        while (dirent* e = readdir(d)) {
            const pid_t p = atoi(e->d_name);
            if (p > 0) pids.push_back(p);
        }
        closedir(d);
    }
    return pids;
}

std::vector<pid_t> children_of(pid_t parent) {
    std::vector<pid_t> out;
    for (pid_t p : all_pids())
        if (parent_of(p) == parent) out.push_back(p);
    return out;
}

// Every process below `root` right now
std::vector<pid_t> descendants_of(pid_t root) {
    std::vector<std::pair<pid_t, pid_t>> links;
    for (pid_t p : all_pids()) links.emplace_back(p, parent_of(p));
    std::vector<pid_t> out, frontier{root};
    while (!frontier.empty()) {
        const pid_t parent = frontier.back();
        frontier.pop_back();
        for (const auto& [child, ppid] : links) {
            if (ppid == parent) {
                out.push_back(child);
                frontier.push_back(child);
            }
        }
    }
    return out;
}

// As a subreaper: kill every child until none is left (orphaned
// grandchildren become children as their parents die)
void kill_own_tree() {
    const int64_t deadline = monotonic_ms() + 5000;
    while (monotonic_ms() < deadline) {
        while (waitpid(-1, nullptr, WNOHANG) > 0) {
        }
        const auto kids = children_of(getpid());
        if (kids.empty()) {
            if (waitpid(-1, nullptr, WNOHANG) < 0 && errno == ECHILD) return;
        }
        for (pid_t k : kids) kill(k, SIGKILL);
        usleep(10000);
    }
}

// The keeper: subreaper for init and everything it starts. Exits with
// init's status (128 + signal when killed) after killing the rest, or
// with 0 after a SIGTERM.
[[noreturn]] void keeper_main(const std::vector<std::string>& argv, const std::vector<std::string>& env,
                              const std::string& cwd, int log, int report_fd) {
    prctl(PR_SET_PDEATHSIG, SIGTERM);
    prctl(PR_SET_CHILD_SUBREAPER, 1);
    redirect_stdio(log);
    close_other_fds(report_fd);
    sigset_t set;
    sigemptyset(&set);
    for (int s : {SIGCHLD, SIGTERM, SIGINT, SIGHUP}) sigaddset(&set, s);
    sigprocmask(SIG_BLOCK, &set, nullptr);

    const pid_t init = fork();
    if (init == 0) {
        sigprocmask(SIG_UNBLOCK, &set, nullptr);
        close(report_fd);
        if (chdir(cwd.c_str()) != 0) _exit(126);
        auto args = cstrings(argv);
        auto envp = cstrings(env);
        execve(args[0], args.data(), envp.data());
        fprintf(stderr, "exec %s: %s\n", args[0], strerror(errno));
        _exit(127);
    }
    (void)!write(report_fd, &init, sizeof init);
    close(report_fd);
    if (init < 0) _exit(125);
    for (;;) {
        siginfo_t info{};
        if (sigwaitinfo(&set, &info) < 0) continue;
        if (info.si_signo != SIGCHLD) {
            kill_own_tree();
            _exit(0);
        }
        int st = 0;
        for (pid_t w; (w = waitpid(-1, &st, WNOHANG)) > 0;) {
            if (w != init) continue;
            const int code = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
            fprintf(stderr, "--- init exited: %d\n", code);
            kill_own_tree();
            _exit(code);
        }
    }
}

// Waits up to timeout_ms for pid, SIGKILLs it after that
void reap(pid_t& pid, int signal_first, int timeout_ms) {
    if (pid <= 0) return;
    if (signal_first) kill(pid, signal_first);
    const int64_t deadline = monotonic_ms() + timeout_ms;
    for (;;) {
        const pid_t w = waitpid(pid, nullptr, WNOHANG);
        if (w == pid || (w < 0 && errno == ECHILD)) break;
        if (monotonic_ms() >= deadline) {
            kill(pid, SIGKILL);
            waitpid(pid, nullptr, 0);
            break;
        }
        usleep(20000);
    }
    pid = -1;
}

// True once pid has exited (reaped), with its exit code
bool exited(pid_t pid, int* code) {
    if (pid <= 0) return false;
    int st = 0;
    const pid_t w = waitpid(pid, &st, WNOHANG);
    if (w != pid) return false;
    if (code) *code = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
    return true;
}

// The last `lines` lines of a file, NULs (kmsg records) as line breaks
std::string tail_file(const std::string& path, size_t lines, size_t max_bytes = 65536) {
    const int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) return "";
    struct stat st{};
    fstat(fd, &st);
    const off_t from = st.st_size > (off_t)max_bytes ? st.st_size - (off_t)max_bytes : 0;
    std::string text(st.st_size - from, '\0');
    const ssize_t n = pread(fd, text.data(), text.size(), from);
    close(fd);
    text.resize(n > 0 ? (size_t)n : 0);
    std::replace(text.begin(), text.end(), '\0', '\n');
    auto all = split_lines(text);
    all.erase(std::remove(all.begin(), all.end(), std::string()), all.end());
    const size_t first = all.size() > lines ? all.size() - lines : 0;
    std::string out;
    for (size_t i = first; i < all.size(); ++i) out += all[i] + "\n";
    return out;
}

} // namespace

const char* state_name(Instance::State s) { return kStateNames[(int)s]; }


std::vector<std::string> split_words(const std::string& text) {
    std::vector<std::string> out;
    std::istringstream in(text);
    std::string word;
    while (in >> word) out.push_back(word);
    return out;
}

// Optional ADB-controllable debug knobs under <instance>/debug/:
//   preboot.sh     shell hook run as the app user before guest init
//   init_cmd       guest command + args (default "/system/bin/init second_stage")
//   tawcroot_args  extra libtawcroot flags before --
//   extra_binds    one "-b src:dst[:ro]" spec per line
//   env            one NAME=VALUE per line, merged into the guest env
// Copy <instance>/debug/overlay/** into the extracted rootfs before boot.
// Lets testers push images, init binaries, .rc files or prop edits with ADB
// without rebuilding the APK.
bool mkdir_p(const std::string& path) {
    std::string cur;
    for (size_t i = 0; i <= path.size(); i++) {
        if (i < path.size() && path[i] != '/') { cur.push_back(path[i]); continue; }
        if (cur.empty() || cur == "/.") { if (i < path.size()) cur.push_back('/'); continue; }
        if (mkdir(cur.c_str(), 0755) != 0 && errno != EEXIST) return false;
        if (i < path.size()) cur.push_back('/');
    }
    return true;
}

bool copy_one_file(const std::string& src, const std::string& dst, std::string* error) {
    struct stat st;
    if (stat(src.c_str(), &st) != 0) { if (error) *error = "overlay stat " + src + ": " + strerror(errno); return false; }
    int mode = st.st_mode & 0777;
    // init silently skips any *.rc that is group/other-writable
    // ("Skipping insecure file"), dropping the whole override.
    if (dst.size() >= 3 && dst.compare(dst.size() - 3, 3, ".rc") == 0) mode &= ~0022;
    const int in = open(src.c_str(), O_RDONLY | O_CLOEXEC);
    if (in < 0) { if (error) *error = "overlay open " + src + ": " + strerror(errno); return false; }
    const int out = open(dst.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, mode);
    if (out < 0) { close(in); if (error) *error = "overlay create " + dst + ": " + strerror(errno); return false; }
    char buf[65536];
    bool ok = true;
    for (;;) {
        const ssize_t n = read(in, buf, sizeof buf);
        if (n == 0) break;
        if (n < 0) { if (errno == EINTR) continue; ok = false; break; }
        ssize_t off = 0;
        while (off < n) {
            const ssize_t w = write(out, buf + off, (size_t)(n - off));
            if (w < 0) { if (errno == EINTR) continue; ok = false; break; }
            off += w;
        }
        if (!ok) break;
    }
    if (ok) fchmod(out, (mode_t)mode);
    close(in);
    close(out);
    if (!ok && error) *error = "overlay copy " + src + " -> " + dst + ": " + strerror(errno);
    return ok;
}

bool copy_overlay_tree(const std::string& src, const std::string& dst, std::string* error) {
    DIR* d = opendir(src.c_str());
    if (!d) {
        if (errno == ENOENT) return true;
        if (error) *error = "overlay opendir " + src + ": " + strerror(errno);
        return false;
    }
    if (!mkdir_p(dst)) { closedir(d); if (error) *error = "overlay mkdir " + dst + ": " + strerror(errno); return false; }
    bool ok = true;
    while (dirent* e = readdir(d)) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        const std::string sp = src + "/" + e->d_name;
        const std::string dp = dst + "/" + e->d_name;
        struct stat st;
        if (lstat(sp.c_str(), &st) != 0) { ok = false; if (error) *error = "overlay lstat " + sp + ": " + strerror(errno); break; }
        if (S_ISDIR(st.st_mode)) { if (!copy_overlay_tree(sp, dp, error)) { ok = false; break; } }
        else if (S_ISREG(st.st_mode)) { if (!copy_one_file(sp, dp, error)) { ok = false; break; } }
        else if (S_ISLNK(st.st_mode)) {
            char target[4096];
            const ssize_t n = readlink(sp.c_str(), target, sizeof target - 1);
            if (n < 0) { ok = false; if (error) *error = "overlay readlink " + sp + ": " + strerror(errno); break; }
            target[n] = 0;
            unlink(dp.c_str());
            if (symlink(target, dp.c_str()) != 0) { ok = false; if (error) *error = "overlay symlink " + dp + ": " + strerror(errno); break; }
        }
    }
    closedir(d);
    return ok;
}

bool apply_debug_overlay(const Layout& l, std::string* error) {
    return copy_overlay_tree(l.instance + "/debug/overlay", l.rootfs, error);
}

bool run_debug_preboot(const Layout& l, std::string* error) {
    const std::string debug_dir = l.instance + "/debug";
    const std::string script = debug_dir + "/preboot.sh";
    if (!is_regular_file(script)) return true;
    const int log = open_log(l.logs + "/preboot.log", true);
    const pid_t pid = fork();
    if (pid == 0) {
        prctl(PR_SET_PDEATHSIG, SIGKILL);
        redirect_stdio(log);
        close_other_fds();
        if (chdir(l.instance.c_str()) != 0) _exit(126);
        setenv("INSTANCE", l.instance.c_str(), 1);
        setenv("WORK", l.work.c_str(), 1);
        setenv("ROOTFS", l.rootfs.c_str(), 1);
        execl("/system/bin/sh", "sh", script.c_str(), (char*)nullptr);
        _exit(127);
    }
    if (log >= 0) close(log);
    if (pid < 0) {
        if (error) *error = std::string("preboot fork: ") + strerror(errno);
        return false;
    }
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    if (WIFEXITED(st) && WEXITSTATUS(st) == 0) return true;
    if (error) *error = "debug/preboot.sh failed (exit " + std::to_string(WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st)) + "), see preboot.log";
    return false;
}

Instance::Instance(InstanceConfig cfg) : cfg_(std::move(cfg)), layout_(layout_for(cfg_.path)) {}

Instance::~Instance() { teardown(); }

bool Instance::start(std::string* error) {
    if (active()) {
        if (error) *error = "instance is already running";
        return false;
    }
    for (const char* tool : {"libtawcroot.so", "libbinderd.so", "libvine_wl.so", "libvine_pulse.so", "libvine_lmkd.so"}) {
        if (!is_regular_file(cfg_.lib_dir + "/" + tool)) {
            if (error) *error = std::string("this build has no ") + tool;
            return false;
        }
    }
    for (const char* tool : {"libvine_kumquat.so", "libgfxstream_backend.so", "libvine_vk_gfxstream.so"}) {
        if (cfg_.gpu && !is_regular_file(cfg_.lib_dir + "/" + tool)) {
            if (error) *error = "this build has no GPU acceleration";
            return false;
        }
    }
    if (!acquire_lock(error)) return false;
    if (!mkdirs(layout_.logs)) {
        if (error) *error = "could not create " + layout_.logs;
        release_lock();
        return false;
    }
    error_.clear();
    booted_ = false;
    const std::string log_path = layout_.logs + "/prepare.log";
    const int log = open_log(log_path, true);
    prep_pid_ = fork();
    if (prep_pid_ == 0) {
        prctl(PR_SET_PDEATHSIG, SIGKILL);
        redirect_stdio(log);
        close_other_fds();
        PrepOptions o;
        o.lib_dir = cfg_.lib_dir;
        o.rom_profiles_path = cfg_.rom_profiles_path;
        o.patch_packs_bundled_path = cfg_.patch_packs_bundled_path;
        o.patch_packs_user_path = cfg_.patch_packs_user_path;
        o.dpi = cfg_.dpi;
        o.host_has_32bit = cfg_.host_has_32bit;
        o.gpu = cfg_.gpu;
        o.ram_mb = cfg_.ram_mb;
        std::string why;
        const bool ok = extract_rootfs(layout_, &why) && prepare_rootfs(layout_, o, &why);
        if (!ok) fprintf(stderr, "%s\n", why.c_str());
        _exit(ok ? 0 : 1);
    }
    if (log >= 0) close(log);
    if (prep_pid_ < 0) {
        if (error) *error = std::string("fork: ") + strerror(errno);
        release_lock();
        return false;
    }
    state_ = State::Booting;
    phase_ = Phase::Preparing;
    phase_since_ms_ = monotonic_ms();
    last_keyguard_ms_ = 0;
    keyguard_dismiss_attempts_ = 0;
    return true;
}

bool Instance::launch_services(std::string* error) {
    const std::string lib = cfg_.lib_dir + "/";
    const std::string& W = layout_.work;
    // Paths relative to W: the app data dir leaves no room in sun_path
    binderd_pid_ = spawn({lib + "libbinderd.so", "binderfs"}, W, layout_.logs + "/binderd.log");
    wl_pid_ = spawn({lib + "libvine_wl.so", "--socket", "run/wayland-0", "--vinefb", layout_.vinefb, "--create",
                     std::to_string(cfg_.width) + "x" + std::to_string(cfg_.height), "--input", "input",
                     "--refresh", std::to_string(std::clamp(cfg_.refresh_hz, 1, 240))},
                    W, layout_.logs + "/vine_wl.log");
    pulse_pid_ = spawn({lib + "libvine_pulse.so", "--socket", "run/pulse/native"}, W, layout_.logs + "/vine_pulse.log");
    // Optional host-side Camera2 bridge; guest sees run/ via /run/user/1000 bind.
    if (path_exists(lib + "libvine_camera.so")) {
        camera_pid_ = spawn({lib + "libvine_camera.so", "--socket", "run/vine_camera.sock"},
                            W, layout_.logs + "/vine_camera.log");
    }
    // The guest's GPU and gralloc service, its sockets in /run/user/1000
    if (cfg_.gpu) {
        kumquat_pid_ = spawn({lib + "libvine_kumquat.so", "kumquat-gpu-0", "vine-gralloc",
                              vine::display::gpu_ahb_socket(layout_.vinefb)}, layout_.run,
                             layout_.logs + "/vine_kumquat.log");
    }
    if (binderd_pid_ < 0 || wl_pid_ < 0 || pulse_pid_ < 0 || (cfg_.gpu && kumquat_pid_ < 0)) {
        if (error) *error = std::string("fork: ") + strerror(errno);
        return false;
    }
    return true;
}

static std::vector<std::string> binds(const Layout& l) {
    std::vector<std::string> out;
    for (const auto& b : std::vector<std::string>{
             l.binderfs + ":/dev/binderfs", l.data + ":/data", "/proc:/proc", "/sys:/sys", "/dev/null:/dev/null",
             "/dev/zero:/dev/zero", "/dev/random:/dev/random", "/dev/urandom:/dev/urandom", "/dev/ptmx:/dev/ptmx",
             "/dev/pts:/dev/pts", l.run + ":/run/user/1000"}) {
        out.push_back("-b");
        out.push_back(b);
    }
    return out;
}

std::vector<std::string> Instance::guest_env() const {
    std::vector<std::string> env;
    bool has_path = false;
    for (const auto& [k, v] : parse_environ_rc(read_file(layout_.rootfs + "/init.environ.rc").value_or(""))) {
        env.push_back(k + "=" + v);
        has_path = has_path || k == "PATH";
    }
    if (!has_path) env.push_back(std::string("PATH=") + kGuestPath);
    return env;
}

bool Instance::launch_init(std::string* error) {
    const std::string debug_dir = layout_.instance + "/debug";
    if (!apply_debug_overlay(layout_, error)) return false;
    if (!run_debug_preboot(layout_, error)) return false;
    std::vector<std::string> argv = {cfg_.lib_dir + "/libtawcroot.so", "-r", layout_.rootfs, "--init", "--all-caps", "--fake-net", "--cgroup", "--owners"};
    for (const auto& a : split_words(read_file(debug_dir + "/tawcroot_args").value_or(""))) argv.push_back(a);
    for (const auto& b : binds(layout_)) argv.push_back(b);
    if (const auto extra = read_file(debug_dir + "/extra_binds")) {
        std::istringstream in(*extra);
        std::string line;
        while (std::getline(in, line)) {
            while (!line.empty() && (line.back() == ' ' || line.back() == '\t' || line.back() == '\r')) line.pop_back();
            if (line.empty() || line[0] == '#') continue;
            argv.push_back("-b");
            argv.push_back(line);
        }
    }
    argv.push_back("--");
    auto cmd = split_words(read_file(debug_dir + "/init_cmd").value_or(""));
    if (cmd.empty()) cmd = {"/system/bin/init", "second_stage"};
    for (const auto& a : cmd) argv.push_back(a);
    auto env = guest_env();
    if (const auto extra_env = read_file(debug_dir + "/env")) {
        std::map<std::string, std::string> overrides;
        std::istringstream in(*extra_env);
        std::string line;
        while (std::getline(in, line)) {
            while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
            const size_t eq = line.find('=');
            if (eq != std::string::npos && eq > 0 && line[0] != '#') overrides[line.substr(0, eq)] = line.substr(eq + 1);
        }
        for (auto& entry : env) {
            const size_t eq = entry.find('=');
            if (eq == std::string::npos) continue;
            auto it = overrides.find(entry.substr(0, eq));
            if (it != overrides.end()) {
                entry = it->first + "=" + it->second;
                it->second.clear();
            }
        }
        for (const auto& [k, v] : overrides) {
            if (!v.empty()) env.push_back(k + "=" + v);
        }
    }

    int report[2];
    if (pipe2(report, O_CLOEXEC) != 0) {
        if (error) *error = std::string("pipe: ") + strerror(errno);
        return false;
    }
    const int log = open_log(layout_.logs + "/init.log", true);
    keeper_pid_ = fork();
    if (keeper_pid_ == 0) {
        close(report[0]);
        keeper_main(argv, env, layout_.rootfs, log, report[1]); // init (and every service it forks) starts at the guest's /
    }
    close(report[1]);
    if (log >= 0) close(log);
    if (keeper_pid_ < 0) {
        close(report[0]);
        if (error) *error = std::string("fork: ") + strerror(errno);
        return false;
    }
    pid_t init = -1;
    const bool got = read(report[0], &init, sizeof init) == (ssize_t)sizeof init;
    close(report[0]);
    init_pid_ = got ? init : -1;
    return true;
}

void Instance::poll() {
    for (auto it = detached_.begin(); it != detached_.end();) {
        if (exited(*it, nullptr)) it = detached_.erase(it);
        else ++it;
    }
    if (!active()) return;
    int code = 0;
    std::string why;
    switch (phase_) {
    case Phase::Preparing:
        if (!exited(prep_pid_, &code)) return;
        prep_pid_ = -1;
        if (code != 0) {
            const std::string msg = tail_file(layout_.logs + "/prepare.log", 1);
            return fail("Preparing the rootfs failed: " + (msg.empty() ? "exit " + std::to_string(code) : msg.substr(0, msg.size() - 1)));
        }
        if (!launch_services(&why)) return fail(why);
        phase_ = Phase::WaitBinderd;
        phase_since_ms_ = monotonic_ms();
        return;
    case Phase::WaitBinderd:
        if (exited(binderd_pid_, &code)) {
            binderd_pid_ = -1;
            return fail("binderd exited (" + std::to_string(code) + ")");
        }
        if (!path_exists(layout_.binderfs + "/ready")) {
            if (monotonic_ms() - phase_since_ms_ > kBinderdStartMs) fail("binderd did not start");
            return;
        }
        if (!launch_init(&why)) return fail(why);
        phase_ = Phase::Booting;
        phase_since_ms_ = monotonic_ms();
        return;
    case Phase::Booting:
    case Phase::Up:
        break;
    case Phase::Idle:
        return;
    }
    if (exited(keeper_pid_, &code)) {
        keeper_pid_ = -1;
        return fail("Android stopped (init exited with " + std::to_string(code) + ")");
    }
    if (exited(binderd_pid_, &code)) {
        binderd_pid_ = -1;
        return fail("binderd exited (" + std::to_string(code) + ")");
    }
    if (exited(wl_pid_, &code)) {
        wl_pid_ = -1;
        return fail("The display server exited (" + std::to_string(code) + ")");
    }
    if (exited(kumquat_pid_, &code)) {
        kumquat_pid_ = -1;
        return fail("The GPU server exited (" + std::to_string(code) + ")");
    }
    if (exited(pulse_pid_, nullptr)) pulse_pid_ = -1; // the guest goes on without sound
    if (exited(camera_pid_, nullptr)) camera_pid_ = -1; // the guest goes on without camera
    if (phase_ == Phase::Booting) {
        if (path_exists(layout_.run + "/boot_completed")) {
            booted_ = true;
            phase_ = Phase::Up;
            if (state_ == State::Booting) state_ = State::Running;
        } else if (monotonic_ms() - phase_since_ms_ > (int64_t)cfg_.boot_timeout_s * 1000) {
            fail("Android did not finish booting in " + std::to_string(cfg_.boot_timeout_s) + " s");
        }
    }
    // The guest shows SystemUI's keyguard after boot ("Unlock for all
    // features and data"). prep sets lockscreen.disabled=1, which keeps the
    // keyguard off once it has been dismissed; dismiss it shortly after boot
    // (a few attempts cover SystemUI still coming up at boot_completed).
    // Staying awake is handled by stay_on_while_plugged_in (prep), not input.
    if (phase_ == Phase::Up && keyguard_dismiss_attempts_ < 10) {
        const int64_t now = monotonic_ms();
        if (now - last_keyguard_ms_ >= 3000) {
            last_keyguard_ms_ = now;
            ++keyguard_dismiss_attempts_;
            exec_detached({"wm", "dismiss-keyguard"});
            if (!post_boot_done_) {
                post_boot_done_ = true;
                // Writing Settings.Secure lockscreen.disabled before boot is
                // not enough on Android 17/ColorOS: LockSettingsService caches
                // the disabled state and still shows a swipeable lockscreen.
                // The supported locksettings command updates both.
                exec_detached({"locksettings", "set-disabled", "true"});
                // Match the same build.prop sources as rootless_prep.cpp so
                // vendor/odm-identified ROMs select the exact same profile.
                std::string build_prop;
                for (const char* prop_file : {"/system/build.prop", "/vendor/build.prop",
                                              "/vendor/odm/etc/build.prop"}) {
                    if (auto t = read_file(layout_.rootfs + prop_file)) build_prop += *t;
                }
                const RomProfile profile = load_rom_profile(
                    cfg_.rom_profiles_path,
                    build_prop,
                    cfg_.path + "/debug/rom-profile.json");
                // (a) Profile-driven post-boot package disables.
                for (const auto& pkg : profile.disable_packages) {
                    // --user 0: bare `pm disable-user` silently skips packages
                    // that live in an APEX (e.g. com.google.android.gms) early in boot.
                    if (!pkg.empty()) exec_detached({"pm", "disable-user", "--user", "0", pkg});
                }
                // OneUI's PackageManager skips system apps outside its allow list
                // ("Package is not in allowed list"), so install the bundled browser
                // as a user app. Once only: an uninstall by the user must stick.
                exec_detached({"sh", "-c",
                    "m=/data/misc/vine_browser_installed; [ -e $m ] && exit 0; "
                    "pm path de.baumann.browser >/dev/null 2>&1 && exit 0; "
                    "for a in /product/app /system/app; do "
                    "[ -f $a/FossBrowser/FossBrowser.apk ] || continue; "
                    "cp $a/FossBrowser/FossBrowser.apk /data/local/tmp/vine_browser.apk && "
                    "pm install -r /data/local/tmp/vine_browser.apk && : > $m; "
                    "rm -f /data/local/tmp/vine_browser.apk; break; done"});
                // OEM factory apps supplied by the user in <instance>/debug/apks/:
                // prep staged them under /data/misc/vine_factory/apps/<name>/ with
                // a .fingerprint file; install single APKs via `pm install -r` and
                // split APK folders via `pm install-create/write/commit`, logging
                // pm output under /data/misc/vine_factory/logs/<name>.log and
                // retrying failures across boots up to 5 times per fingerprint.
                exec_detached({"sh", "-c",
                    "base=/data/misc/vine_factory; "
                    "apps=\"$base/apps\"; state=\"$base/state\"; logs=\"$base/logs\"; "
                    "max_retries=5; "
                    "[ -d \"$apps\" ] || exit 0; "
                    "mkdir -p \"$state\" \"$logs\"; "
                    "for d in \"$apps\"/*; do "
                    "  [ -d \"$d\" ] || continue; "
                    "  [ -f \"$d/.fingerprint\" ] || continue; "
                    "  name=$(basename \"$d\"); "
                    "  fp=$(cat \"$d/.fingerprint\"); "
                    "  [ -n \"$fp\" ] || continue; "
                    "  installed=$(cat \"$state/$name.installed\" 2>/dev/null); "
                    "  [ \"$fp\" = \"$installed\" ] && continue; "
                    "  fail_fp=$(cat \"$state/$name.fail_fp\" 2>/dev/null); "
                    "  if [ \"$fail_fp\" = \"$fp\" ]; then "
                    "    retries=$(cat \"$state/$name.retries\" 2>/dev/null); "
                    "  else retries=0; fi; "
                    "  case \"$retries\" in ''|*[!0-9]*) retries=0 ;; esac; "
                    "  [ \"$retries\" -ge \"$max_retries\" ] && continue; "
                    "  count=0; "
                    "  for f in \"$d\"/*.apk; do [ -f \"$f\" ] || continue; count=$((count + 1)); done; "
                    "  [ \"$count\" -gt 0 ] || continue; "
                    "  log=\"$logs/$name.log\"; "
                    "  tmp=\"/data/local/tmp/vine_factory_$$\"; "
                    "  rm -rf \"$tmp\"; mkdir -p \"$tmp\"; "
                    "  attempt=$((retries + 1)); "
                    "  printf '=== %s attempt %d/%d fp=%s ===\\n' \"$(date 2>/dev/null || echo unknown)\" \"$attempt\" \"$max_retries\" \"$fp\" >> \"$log\"; "
                    "  ok=0; "
                    "  if [ \"$count\" -eq 1 ]; then "
                    "    for f in \"$d\"/*.apk; do "
                    "      [ -f \"$f\" ] || continue; "
                    "      if cp \"$f\" \"$tmp/base.apk\" >> \"$log\" 2>&1; then "
                    "        out=$(pm install -r \"$tmp/base.apk\" 2>&1); rc=$?; "
                    "        printf '%s\\n(rc=%d)\\n' \"$out\" \"$rc\" >> \"$log\"; "
                    "        [ \"$rc\" -eq 0 ] && ok=1; "
                    "      else printf 'cp failed for %s\\n' \"$f\" >> \"$log\"; fi; "
                    "      break; "
                    "    done; "
                    "  else "
                    "    out=$(pm install-create -r 2>&1); rc=$?; "
                    "    printf 'install-create: %s (rc=%d)\\n' \"$out\" \"$rc\" >> \"$log\"; "
                    "    sid=$(printf '%s\\n' \"$out\" | sed -n 's/.*\\[\\([0-9][0-9]*\\)\\].*/\\1/p' | head -n 1); "
                    "    if [ \"$rc\" -eq 0 ] && [ -n \"$sid\" ]; then "
                    "      idx=0; wok=1; "
                    "      for f in \"$d\"/*.apk; do "
                    "        [ -f \"$f\" ] || continue; "
                    "        dst=\"$tmp/split_${idx}.apk\"; "
                    "        if ! cp \"$f\" \"$dst\" >> \"$log\" 2>&1; then "
                    "          printf 'cp failed for %s\\n' \"$f\" >> \"$log\"; wok=0; break; fi; "
                    "        sz=$(wc -c < \"$dst\" | tr -d ' '); "
                    "        wout=$(pm install-write -S \"$sz\" \"$sid\" \"split_${idx}.apk\" \"$dst\" 2>&1); wrc=$?; "
                    "        printf 'install-write[%d]: %s (rc=%d)\\n' \"$idx\" \"$wout\" \"$wrc\" >> \"$log\"; "
                    "        if [ \"$wrc\" -ne 0 ]; then wok=0; break; fi; "
                    "        idx=$((idx + 1)); "
                    "      done; "
                    "      if [ \"$wok\" -eq 1 ] && [ \"$idx\" -gt 0 ]; then "
                    "        cout=$(pm install-commit \"$sid\" 2>&1); crc=$?; "
                    "        printf 'install-commit: %s (rc=%d)\\n' \"$cout\" \"$crc\" >> \"$log\"; "
                    "        if [ \"$crc\" -eq 0 ]; then ok=1; else pm install-abandon \"$sid\" >> \"$log\" 2>&1; fi; "
                    "      else pm install-abandon \"$sid\" >> \"$log\" 2>&1; fi; "
                    "    fi; "
                    "  fi; "
                    "  rm -rf \"$tmp\"; "
                    "  if [ \"$ok\" -eq 1 ]; then "
                    "    printf '%s' \"$fp\" > \"$state/$name.installed\"; "
                    "    rm -f \"$state/$name.fail_fp\" \"$state/$name.retries\" \"$d\"/*.apk; "
                    "  else "
                    "    printf '%s' \"$fp\" > \"$state/$name.fail_fp\"; "
                    "    printf '%d\\n' \"$attempt\" > \"$state/$name.retries\"; "
                    "  fi; "
                    "done"});
                if (profile.sync_timezone) {
#ifdef __ANDROID__
                    char host_tz[PROP_VALUE_MAX] = {};
                    if (__system_property_get("persist.sys.timezone", host_tz) > 0 && host_tz[0]) {
                        exec_detached({"setprop", "persist.sys.timezone", host_tz});
                        exec_detached({"am", "broadcast", "-a", "android.intent.action.TIMEZONE_CHANGED", "--es", "time-zone", host_tz});
                        exec_detached({"settings", "put", "global", "auto_time_zone", "0"});
                        exec_detached({"service", "call", "alarm", "3", "s16", host_tz});
                    }
                    // Same basic default as the host OS: language/locale.
                    char host_locale[PROP_VALUE_MAX] = {};
                    if (__system_property_get("persist.sys.locale", host_locale) > 0 && host_locale[0]) {
                        exec_detached({"setprop", "persist.sys.locale", host_locale});
                        exec_detached({"settings", "put", "system", "system_locales", host_locale});
                    }
#endif
                }
                // Skip the first-boot setup wizard (OriginOS/AOSP/GMS wizards):
                // mark the device provisioned and the user set up, force-stop the
                // wizard package and go HOME so the launcher comes up instead.
                // The values mirror the host OS defaults (see the props editor).
                exec_detached({"settings", "put", "global", "device_provisioned", "1"});
                exec_detached({"settings", "put", "secure", "user_setup_complete", "1"});
                exec_detached({"sh", "-c",
                    "for p in com.vivo.setupwizard com.google.android.setupwizard "
                    "com.android.setupwizard com.oplus.setupwizard "
                    "com.samsung.android.setupwizard com.motorola.setup; do "
                    "pm path $p >/dev/null 2>&1 && pm disable-user --user 0 $p >/dev/null 2>&1 && am force-stop $p; done; "
                    "am start -a android.intent.action.MAIN -c android.intent.category.HOME >/dev/null 2>&1"});
                // (b) Profile-driven logical wm size/density scaling.
                if (should_override_logical_display(profile, cfg_.width)) {
                    exec_detached({"wm", "size", std::to_string(profile.logical_width) + "x" +
                                               std::to_string(profile.logical_height)});
                    exec_detached({"wm", "density", std::to_string(profile.logical_density)});
                } else {
                    // wm size/density overrides persist in the guest's settings; a
                    // previous boot's override would otherwise survive a profile change.
                    exec_detached({"wm", "size", "reset"});
                    exec_detached({"wm", "density", "reset"});
                }
            }
        }
    }
}

void Instance::fail(const std::string& why) {
    teardown();
    error_ = why;
    state_ = State::Error;
}

void Instance::teardown() {
    if (state_ == State::Paused) resume();
    reap(prep_pid_, SIGKILL, 1000);
    reap(keeper_pid_, SIGTERM, 8000);
    reap(binderd_pid_, SIGTERM, 2000);
    reap(kumquat_pid_, SIGTERM, 2000);
    reap(wl_pid_, SIGTERM, 2000);
    reap(pulse_pid_, SIGTERM, 2000);
    reap(camera_pid_, SIGTERM, 2000);
    for (pid_t& p : detached_) reap(p, SIGKILL, 1000);
    detached_.clear();
    if (input_fd_ >= 0) close(input_fd_);
    input_fd_ = -1;
    init_pid_ = -1;
    phase_ = Phase::Idle;
    release_lock();
}

// One owner per instance. The lock is a file in rootless/ holding the helper's
// pid: a second helper (a manual hot-helper next to the app's) refuses to start
// the same instance instead of booting a duplicate init tree. A lock whose pid
// is gone is stale and is taken over.
bool Instance::acquire_lock(std::string* error) {
    if (lock_held_) return true;
    if (!mkdirs(layout_.work)) {
        if (error) *error = "could not create " + layout_.work;
        return false;
    }
    lock_path_ = layout_.work + "/instance.lock";
    for (int attempt = 0; attempt < 2; ++attempt) {
        const int fd = open(lock_path_.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
        if (fd >= 0) {
            const std::string body = std::to_string((long)getpid()) + "\n";
            (void)!write(fd, body.data(), body.size());
            close(fd);
            lock_held_ = true;
            return true;
        }
        if (errno != EEXIST) {
            if (error) *error = "instance lock " + lock_path_ + ": " + strerror(errno);
            return false;
        }
        pid_t owner = 0;
        if (FILE* f = fopen(lock_path_.c_str(), "re")) {
            if (fscanf(f, "%d", &owner) != 1) owner = 0;
            fclose(f);
        }
        const bool alive = owner > 1 && owner != getpid() && (kill(owner, 0) == 0 || errno == EPERM);
        if (alive) {
            if (error) *error = "instance is locked by helper pid " + std::to_string((long)owner);
            return false;
        }
        unlink(lock_path_.c_str());
    }
    if (error) *error = "could not take the instance lock " + lock_path_;
    return false;
}

void Instance::release_lock() {
    if (!lock_held_) return;
    unlink(lock_path_.c_str());
    lock_held_ = false;
}

void Instance::stop() {
    teardown();
    error_.clear();
    state_ = State::Stopped;
}

bool Instance::pause() {
    if (state_ != State::Running || keeper_pid_ <= 0) return false;
    // Twice: a process forked during the first pass is caught by the second
    for (int pass = 0; pass < 2; ++pass)
        for (pid_t p : descendants_of(keeper_pid_)) kill(p, SIGSTOP);
    state_ = State::Paused;
    return true;
}

bool Instance::resume() {
    if (state_ != State::Paused) return false;
    if (keeper_pid_ > 0)
        for (pid_t p : descendants_of(keeper_pid_)) kill(p, SIGCONT);
    state_ = State::Running;
    return true;
}

std::vector<std::string> Instance::exec_argv(const std::vector<std::string>& argv) const {
    std::vector<std::string> out = {cfg_.lib_dir + "/libtawcroot.so", "-r", layout_.rootfs, "--owners"};
    for (const auto& b : binds(layout_)) out.push_back(b);
    for (const char* a : {"--", "/system/bin/sh", "-c", "exec \"$@\"", "sh"}) out.push_back(a);
    out.insert(out.end(), argv.begin(), argv.end());
    return out;
}

ExecResult Instance::exec(const std::vector<std::string>& argv, int timeout_ms) const {
    ExecResult r;
    if (phase_ != Phase::Booting && phase_ != Phase::Up) {
        r.error = "instance is not running";
        return r;
    }
    const auto args = exec_argv(argv);
    const auto env = guest_env();
    int out[2];
    if (pipe2(out, O_CLOEXEC) != 0) {
        r.error = std::string("pipe: ") + strerror(errno);
        return r;
    }
    const pid_t pid = fork();
    if (pid == 0) {
        prctl(PR_SET_PDEATHSIG, SIGKILL);
        redirect_stdio(out[1]);
        close_other_fds();
        if (chdir(layout_.rootfs.c_str()) != 0) _exit(126);
        auto a = cstrings(args);
        auto e = cstrings(env);
        execve(a[0], a.data(), e.data());
        _exit(127);
    }
    close(out[1]);
    if (pid < 0) {
        close(out[0]);
        r.error = std::string("fork: ") + strerror(errno);
        return r;
    }
    const int64_t deadline = monotonic_ms() + timeout_ms;
    char buf[4096];
    for (;;) {
        const int64_t left = deadline - monotonic_ms();
        if (left <= 0) {
            r.timed_out = true;
            break;
        }
        pollfd p{out[0], POLLIN, 0};
        const int pr = ::poll(&p, 1, (int)std::min<int64_t>(left, 1000));
        if (pr < 0 && errno != EINTR) break;
        if (pr <= 0) continue;
        const ssize_t n = read(out[0], buf, sizeof buf);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        if (r.output.size() < (1u << 20)) r.output.append(buf, (size_t)n);
    }
    close(out[0]);
    if (r.timed_out) kill(pid, SIGKILL);
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {
    }
    r.exit_code = r.timed_out ? -1 : (WIFEXITED(st) ? WEXITSTATUS(st) : -1);
    return r;
}

void Instance::exec_detached(const std::vector<std::string>& argv) {
    if (phase_ != Phase::Booting && phase_ != Phase::Up) return;
    const auto args = exec_argv(argv);
    const auto env = guest_env();
    const pid_t pid = fork();
    if (pid == 0) {
        prctl(PR_SET_PDEATHSIG, SIGKILL);
        redirect_stdio(-1);
        const int null = open("/dev/null", O_WRONLY);
        if (null >= 0) {
            dup2(null, 1);
            dup2(null, 2);
        }
        close_other_fds();
        if (chdir(layout_.rootfs.c_str()) != 0) _exit(126);
        auto a = cstrings(args);
        auto e = cstrings(env);
        execve(a[0], a.data(), e.data());
        _exit(127);
    }
    if (pid > 0) detached_.push_back(pid);
}

bool Instance::send_input(const std::string& line) {
    if (phase_ != Phase::Booting && phase_ != Phase::Up) return false;
    const std::string msg = line + "\n";
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (input_fd_ < 0) {
            // Through a dir fd: the socket's full path does not fit in sun_path
            const int dir = open(layout_.work.c_str(), O_PATH | O_DIRECTORY | O_CLOEXEC);
            if (dir < 0) return false;
            sockaddr_un sa{};
            sa.sun_family = AF_UNIX;
            snprintf(sa.sun_path, sizeof sa.sun_path, "/proc/self/fd/%d/input", dir);
            const int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
            const bool ok = fd >= 0 && connect(fd, reinterpret_cast<sockaddr*>(&sa), sizeof sa) == 0;
            close(dir);
            if (!ok) {
                if (fd >= 0) close(fd);
                return false;
            }
            timeval tv{0, 200000};
            setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
            input_fd_ = fd;
        }
        if (send(input_fd_, msg.data(), msg.size(), MSG_NOSIGNAL) == (ssize_t)msg.size()) return true;
        close(input_fd_);
        input_fd_ = -1;
    }
    return false;
}

std::string Instance::diagnostics() const {
    std::string out = std::string("Engine: rootless (tawcroot)\nState: ") + state_name(state_) + (booted_ ? ", booted" : "") + "\n";
    if (!error_.empty()) out += "Error: " + error_ + "\n";
    out += "Instance: " + layout_.work + "\n";
    const std::pair<const char*, size_t> logs[] = {
        {"prepare.log", 5}, {"init.log", 30}, {"binderd.log", 10}, {"vine_wl.log", 10}, {"vine_pulse.log", 5}, {"vine_camera.log", 5}, {"vine_kumquat.log", 10}};
    for (const auto& [name, lines] : logs) {
        const std::string t = tail_file(layout_.logs + "/" + name, lines);
        if (!t.empty()) out += std::string("\n--- ") + name + "\n" + t;
    }
    const std::string kmsg = tail_file(layout_.rootfs + "/dev/kmsg", 40);
    if (!kmsg.empty()) out += "\n--- kmsg\n" + kmsg;
    if (booted_ && state_ == State::Running) {
        const ExecResult r = exec({"logcat", "-d", "-t", "80", "-v", "brief"}, 8000);
        if (!r.output.empty()) out += "\n--- logcat\n" + r.output;
    }
    return out;
}

} // namespace vine::rootless
