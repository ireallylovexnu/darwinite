#include "manager.hpp"

#include <atomic>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <string>
#include <unistd.h>

static std::atomic<bool> g_stop{false};

static void on_signal(int) {
    g_stop.store(true);
}

static void print_usage() {
    std::fprintf(stderr,
        "darwinite-init - dinit-style service manager\n"
        "usage: darwinite-init [options]\n"
        "  --service-dir <dir>   service directory (default /etc/dinit.d)\n"
        "  --foreground          stay in foreground (default)\n"
        "  --exit-when-done      exit once no supervised service is active\n"
        "  --check               validate config and exit\n"
        "  --list                print start order and exit\n"
        "  --verbose             log orphans and extra detail\n"
        "  --help                this help\n");
}

int main(int argc, char** argv) {
    std::string dir = "/etc/dinit.d";
    bool verbose = false;
    bool exit_when_done = false;
    bool check_only = false;
    bool list_only = false;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--service-dir" && i + 1 < argc) dir = argv[++i];
        else if (a.rfind("--service-dir=", 0) == 0) dir = a.substr(14);
        else if (a == "--foreground") {}
        else if (a == "--exit-when-done") exit_when_done = true;
        else if (a == "--check") check_only = true;
        else if (a == "--list") list_only = true;
        else if (a == "--verbose" || a == "-v") verbose = true;
        else if (a == "--help" || a == "-h") { print_usage(); return 0; }
        else {
            std::fprintf(stderr, "darwinite-init: unknown argument '%s'\n", a.c_str());
            print_usage();
            return 2;
        }
    }

    di::Manager mgr(dir, verbose, exit_when_done);
    std::string err;
    if (!mgr.load(err) || !mgr.validate(err) || !mgr.order(err)) {
        std::fprintf(stderr, "darwinite-init: %s\n", err.c_str());
        return 1;
    }

    if (mgr.services().empty()) {
        std::fprintf(stderr, "darwinite-init: no services in %s\n", dir.c_str());
        return 1;
    }

    if (list_only) {
        for (int idx : mgr.order()) {
            const di::Service& s = mgr.services()[idx];
            std::printf("%s (%s, restart=%s)\n", s.name.c_str(), di::to_string(s.type),
                        di::to_string(s.restart));
        }
        return 0;
    }
    if (check_only) {
        std::printf("ok: %zu service(s) in %s\n", mgr.services().size(), dir.c_str());
        return 0;
    }

    struct sigaction sa{};
    sa.sa_handler = on_signal;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGTERM, &sa, nullptr);
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGHUP, &sa, nullptr);

    if (getpid() == 1) {
        std::fprintf(stderr, "darwinite-init: running as PID 1\n");
    }

    bool clean = true;
    mgr.run(g_stop, clean);
    return clean ? 0 : 1;
}
