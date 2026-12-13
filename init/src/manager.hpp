
#pragma once
#include "service.hpp"
#include <atomic>
#include <string>
#include <unordered_map>
#include <vector>

namespace di {

class Manager {
public:
    Manager(std::string service_dir, bool verbose, bool exit_when_done);

    bool load(std::string& err);      
    bool validate(std::string& err);  
    bool order(std::string& err);     

    void run(std::atomic<bool>& stop, bool& clean_exit);
    void request_stop() { stop_requested_ = true; }

    const std::vector<Service>& services() const { return services_; }
    const std::vector<int>& order() const { return order_; }

private:
    void start_service(size_t i, bool restarting);
    void launch_process(size_t i);
    void run_oneshot(size_t i);
    void maybe_restart(size_t i, bool ok);
    bool handle_exit(pid_t pid, int status);
    bool any_active() const;
    void stop_all();
    int index_of(const std::string& name) const;
    void log(const std::string& msg) const;

    std::string dir_;
    bool verbose_;
    bool exit_when_done_;
    bool stop_requested_ = false;

    std::vector<Service> services_;
    std::vector<int> order_;
    std::unordered_map<std::string, int> index_;
    std::unordered_map<pid_t, int> by_pid_;
};

} 
