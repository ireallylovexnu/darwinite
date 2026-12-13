
#pragma once
#include "service.hpp"
#include <string>
#include <vector>

namespace di {



bool parse_service_file(const std::string& path, Service& out, std::string& err);


bool load_services(const std::string& dir, std::vector<Service>& out, std::string& err);

} 
