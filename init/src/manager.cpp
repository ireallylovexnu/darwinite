#include "manager.hpp"
#include "config.hpp"
#include "common.hpp"

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <sys/wait.h>
#include <unistd.h>

namespace di {

static const int kMaxRestarts = 100;
static const int kRestartDelayMs = 500;

Manager::Manager(std::string service_dir, bool verbose, bool exit_when_done)
    : dir_(std::move(service_dir)), verbose_(verbose), exit_when_done_(exit_when_done) {}

void Manager::log(const std::string& msg) const {
    std::time_t t = std::time(nullptr);
    std::tm tmv{};
    localtime_r(&t, &tmv);
    char buf[16];
    std::strftime(buf, sizeof buf, "%H:%M:%S", &tmv);
    std::fprintf(stderr, "[%s] %s\n", buf, msg.c_str());
}

int Manager::index_of(const std::string& name) const {
    auto it = index_.find(name);
    return it == index_.end() ? -1 : it->second;
}

bool Manager::load(std::string& err) {
    services_.clear();
    index_.clear();
    if (!load_services(dir_, services_, err)) return false;
    for (size_t i = 0; i < services_.size(); ++i)
        index_[services_[i].name] = static_cast<int>(i);
    return true;
}

bool Manager::validate(std::string& err) {
    for (const auto& s : services_) {
        auto check = [&](const std::vector<std::string>& names, const char* what) -> bool {
            for (const auto& n : names) {
                if (index_of(n) < 0) {
                    err = "service '" + s.name + "' " + what + " unknown service '" + n + "'";
                    return false;
                }
            }
            return true;
        };
        if (!check(s.depends_on, "depends-on")) return false;
        if (!check(s.after, "after")) return false;
        if (!check(s.before, "before")) return false;
    }
    return true;
}

bool Manager::order(std::string& err) {
    size_t n = services_.size();
    std::vector<std::vector<int>> adj(n);
    std::vector<int> indeg(n, 0);
    auto edge = [&](int u, int v) {
        if (u < 0 || v < 0 || u == v) return;
        adj[u].push_back(v);
        indeg[v]++;
    };
    for (size_t i = 0; i < n; ++i) {
        for (const auto& d : services_[i].depends_on) edge(index_of(d), static_cast<int>(i));
        for (const auto& a : services_[i].after) edge(index_of(a), static_cast<int>(i));
        for (const auto& b : services_[i].before) edge(static_cast<int>(i), index_of(b));
    }
    std::vector<int> queue;
    for (size_t i = 0; i < n; ++i) if (indeg[i] == 0) queue.push_back(static_cast<int>(i));
    order_.clear();
    size_t head = 0;
    while (head < queue.size()) {
        int u = queue[head++];
        order_.push_back(u);
        for (int v : adj[u]) if (--indeg[v] == 0) queue.push_back(v);
    }
    if (order_.size() != n) {
        err = "dependency cycle detected among services";
        return false;
    }
    return true;
}

void Manager::launch_process(size_t i) {
    Service& s = services_[i];
    pid_t pid = fork();
    if (pid < 0) {
        log("fork failed for " + s.name + ": " + std::strerror(errno));
        s.state = State::Failed;
        return;
    }
    if (pid == 0) {
        setpgid(0, 0);
        if (!s.workdir.empty()) {
            if (chdir(s.workdir.c_str()) != 0) _exit(127);
        }
        for (const auto& kv : s.env) setenv(kv.first.c_str(), kv.second.c_str(), 1);
        execl("/bin/sh", "sh", "-c", s.command.c_str(), static_cast<char*>(nullptr));
        _exit(127);
    }
    s.pid = pid;
    s.state = State::Running;
    s.ever_started = true;
    by_pid_[pid] = static_cast<int>(i);
    log("started " + s.name + " (pid " + std::to_string(pid) + ")");
}

void Manager::run_oneshot(size_t i) {
    Service& s = services_[i];
    pid_t pid = fork();
    if (pid < 0) {
        log("fork failed for " + s.name + ": " + std::strerror(errno));
        s.state = State::Failed;
        return;
    }
    if (pid == 0) {
        setpgid(0, 0);
        if (!s.workdir.empty()) {
            if (chdir(s.workdir.c_str()) != 0) _exit(127);
        }
        for (const auto& kv : s.env) setenv(kv.first.c_str(), kv.second.c_str(), 1);
        execl("/bin/sh", "sh", "-c", s.command.c_str(), static_cast<char*>(nullptr));
        _exit(127);
    }
    s.pid = pid;
    s.state = State::Starting;
    s.ever_started = true;
    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    s.pid = -1;
    bool ok = WIFEXITED(status) && WEXITSTATUS(status) == 0;
    s.last_status = WIFEXITED(status) ? WEXITSTATUS(status)
                                      : (WIFSIGNALED(status) ? 128 + WTERMSIG(status) : -1);
    s.state = ok ? State::Done : State::Failed;
    log(std::string(ok ? "oneshot done " : "oneshot failed ") + s.name +
        " (status " + std::to_string(s.last_status) + ")");
}

void Manager::start_service(size_t i, bool restarting) {
    Service& s = services_[i];
    if (s.state == State::Running || s.state == State::Starting) return;
    for (const auto& d : s.depends_on) {
        int di = index_of(d);
        if (di < 0) continue;
        const Service& dep = services_[di];
        if (dep.state != State::Running && dep.state != State::Done) {
            log("not starting " + s.name + ": dependency " + d +
                " is " + to_string(dep.state));
            return;
        }
    }
    if (s.type == Type::Oneshot) {
        run_oneshot(i);
        if (s.state == State::Failed && !stop_requested_) {
            bool want = s.restart == Restart::Always || s.restart == Restart::OnFailure;
            if (want && s.restarts < kMaxRestarts) {
                s.restarts++;
                struct timespec ts{0, kRestartDelayMs * 1000000L};
                nanosleep(&ts, nullptr);
                log("restarting " + s.name + " (attempt " + std::to_string(s.restarts) + ")");
                start_service(i, true);
            }
        }
        return;
    }
    launch_process(i);
}

bool Manager::handle_exit(pid_t pid, int status) {
    auto it = by_pid_.find(pid);
    if (it == by_pid_.end()) {
        if (verbose_) log("reaped orphan pid " + std::to_string(pid));
        return false;
    }
    int i = it->second;
    by_pid_.erase(it);
    Service& s = services_[i];
    s.pid = -1;
    s.last_status = WIFEXITED(status) ? WEXITSTATUS(status)
                                      : (WIFSIGNALED(status) ? 128 + WTERMSIG(status) : -1);
    bool ok = WIFEXITED(status) && WEXITSTATUS(status) == 0;
    s.state = ok ? State::Done : State::Failed;
    log(s.name + " exited (status " + std::to_string(s.last_status) + ")");

    if (stop_requested_) { s.state = State::Stopped; return true; }
    bool want = s.restart == Restart::Always ||
                (s.restart == Restart::OnFailure && !ok);
    if (want && s.restarts < kMaxRestarts) {
        s.restarts++;
        struct timespec ts{0, kRestartDelayMs * 1000000L};
        nanosleep(&ts, nullptr);
        if (!stop_requested_) {
            log("restarting " + s.name + " (attempt " + std::to_string(s.restarts) + ")");
            start_service(i, true);
        }
    }
    return true;
}

bool Manager::any_active() const {
    for (const auto& s : services_)
        if (s.state == State::Running || s.state == State::Starting) return true;
    return false;
}

void Manager::stop_all() {
    for (auto& s : services_) {
        if (s.state == State::Running || s.state == State::Starting) {
            if (!s.stop_command.empty()) {
                pid_t p = fork();
                if (p == 0) {
                    execl("/bin/sh", "sh", "-c", s.stop_command.c_str(),
                          static_cast<char*>(nullptr));
                    _exit(127);
                }
            }
            if (s.pid > 0) {
                log("stopping " + s.name);
                kill(-s.pid, SIGTERM);
                kill(s.pid, SIGTERM);
            }
        }
    }
    for (int waited = 0; waited < 5000; waited += 50) {
        bool active = false;
        for (auto& s : services_)
            if (s.state == State::Running || s.state == State::Starting) active = true;
        if (!active) break;
        int status = 0;
        pid_t p;
        while ((p = waitpid(-1, &status, WNOHANG)) > 0) {
            auto it = by_pid_.find(p);
            if (it != by_pid_.end()) {
                services_[it->second].state = State::Stopped;
                services_[it->second].pid = -1;
                by_pid_.erase(it);
            }
        }
        struct timespec ts{0, 50 * 1000000L};
        nanosleep(&ts, nullptr);
    }
    for (auto& s : services_) {
        if (s.state == State::Running || s.state == State::Starting) {
            if (s.pid > 0) {
                log("killing " + s.name);
                kill(-s.pid, SIGKILL);
                kill(s.pid, SIGKILL);
            }
        }
    }
    int status = 0;
    while (waitpid(-1, &status, 0) > 0) {}
}

void Manager::run(std::atomic<bool>& stop, bool& clean_exit) {
    clean_exit = true;
    for (int i : order_) {
        if (stop.load() || stop_requested_) break;
        start_service(static_cast<size_t>(i), false);
    }
    while (!stop.load() && !stop_requested_) {
        if (exit_when_done_ && !any_active()) break;
        int status = 0;
        pid_t p = waitpid(-1, &status, 0);
        if (p > 0) {
            handle_exit(p, status);
        } else if (p < 0) {
            if (errno == EINTR) continue;
            if (errno == ECHILD) {
                if (exit_when_done_ && !any_active()) break;
                struct timespec ts{0, 50 * 1000000L};
                nanosleep(&ts, nullptr);
                continue;
            }
            log(std::string("waitpid: ") + std::strerror(errno));
            clean_exit = false;
            break;
        }
    }
    stop_all();
}

} 
