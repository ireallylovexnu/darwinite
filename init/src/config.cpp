#include "config.hpp"
#include "common.hpp"

#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace di {

bool parse_service_file(const std::string& path, Service& out, std::string& err) {
    std::ifstream f(path);
    if (!f) { err = "cannot open " + path; return false; }

    fs::path p(path);
    out.name = p.stem().string();

    std::string line;
    int lineno = 0;
    while (std::getline(f, line)) {
        ++lineno;
        
        bool in_s = false, in_d = false;
        for (size_t i = 0; i < line.size(); ++i) {
            char c = line[i];
            if (c == '\'' && !in_d) in_s = !in_s;
            else if (c == '"' && !in_s) in_d = !in_d;
            else if (c == '#' && !in_s && !in_d) { line = line.substr(0, i); break; }
        }
        line = trim(line);
        if (line.empty()) continue;

        size_t eq = line.find('=');
        if (eq == std::string::npos) {
            err = path + ":" + std::to_string(lineno) + ": expected key = value";
            return false;
        }
        std::string key = lower(trim(line.substr(0, eq)));
        std::string val = trim(line.substr(eq + 1));
        std::string unq = unquote(val);

        if (key == "type") {
            std::string t = lower(unq);
            if (t == "process") out.type = Type::Process;
            else if (t == "oneshot" || t == "scripted") out.type = Type::Oneshot;
            else if (t == "bgprocess") out.type = Type::BgProcess;
            else { err = path + ":" + std::to_string(lineno) + ": unknown type '" + unq + "'"; return false; }
        } else if (key == "command") {
            out.command = unq;
        } else if (key == "stop-command") {
            out.stop_command = unq;
        } else if (key == "working-dir" || key == "workdir") {
            out.workdir = unq;
        } else if (key == "restart") {
            std::string r = lower(unq);
            if (r == "no" || r == "false") out.restart = Restart::No;
            else if (r == "on-failure" || r == "onfailure") out.restart = Restart::OnFailure;
            else if (r == "always" || r == "true") out.restart = Restart::Always;
            else { err = path + ":" + std::to_string(lineno) + ": unknown restart '" + unq + "'"; return false; }
        } else if (key == "restart-delay") {
            try {
                out.restart_delay = std::stod(unq);
            } catch (...) {
                err = path + ":" + std::to_string(lineno) + ": invalid restart-delay '" + unq + "'";
                return false;
            }
            if (out.restart_delay < 0) out.restart_delay = 0;
        } else if (key == "depends-on" || key == "depends") {
            out.depends_on = split_ws(unq);
        } else if (key == "after") {
            out.after = split_ws(unq);
        } else if (key == "before") {
            out.before = split_ws(unq);
        } else if (key == "env") {
            size_t e = unq.find('=');
            if (e == std::string::npos) {
                err = path + ":" + std::to_string(lineno) + ": env expects KEY=VALUE";
                return false;
            }
            out.env.emplace_back(trim(unq.substr(0, e)), unq.substr(e + 1));
        } else {
            
        }
    }

    if (out.command.empty()) {
        err = path + ": missing required 'command'";
        return false;
    }
    return true;
}

bool load_services(const std::string& dir, std::vector<Service>& out, std::string& err) {
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) { err = "not a directory: " + dir; return false; }
    std::vector<fs::path> files;
    for (auto& e : fs::directory_iterator(dir, ec)) {
        if (e.is_regular_file() && e.path().extension() == ".service")
            files.push_back(e.path());
    }
    std::sort(files.begin(), files.end());
    for (auto& p : files) {
        Service s;
        if (!parse_service_file(p.string(), s, err)) return false;
        out.push_back(std::move(s));
    }
    return true;
}

} 
