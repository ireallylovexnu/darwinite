
#pragma once
#include <string>
#include <vector>
#include <utility>
#include <sys/types.h>

namespace di {

enum class Type { Process, Oneshot, BgProcess };
enum class Restart { No, OnFailure, Always };
enum class State { Stopped, Starting, Running, Done, Failed };

inline const char* to_string(Type t) {
    switch (t) {
        case Type::Oneshot: return "oneshot";
        case Type::BgProcess: return "bgprocess";
        default: return "process";
    }
}
inline const char* to_string(Restart r) {
    switch (r) {
        case Restart::OnFailure: return "on-failure";
        case Restart::Always: return "always";
        default: return "no";
    }
}
inline const char* to_string(State s) {
    switch (s) {
        case State::Starting: return "starting";
        case State::Running: return "running";
        case State::Done: return "done";
        case State::Failed: return "failed";
        default: return "stopped";
    }
}

struct Service {
    
    std::string name;
    Type type = Type::Process;
    Restart restart = Restart::No;
    std::string command;
    std::string stop_command;
    std::string workdir;
    std::vector<std::string> depends_on;
    std::vector<std::string> after;
    std::vector<std::string> before;
    std::vector<std::pair<std::string, std::string>> env;

    double restart_delay = 0.5;
    long long last_start = 0;

    
    pid_t pid = -1;
    State state = State::Stopped;
    int last_status = 0;
    int restarts = 0;
    bool ever_started = false;
};

} 
