#include "app/cli.hpp"
#include "app/application.hpp"

#include <algorithm>
#include <cctype>
#include <iostream>
#include <string>

namespace app {
namespace {

bool valid_id(const std::string& id) {
    return !id.empty() &&
           !std::isspace(static_cast<unsigned char>(id.front())) &&
           !std::isspace(static_cast<unsigned char>(id.back()));
}

}  // namespace

std::string normalize_sku(const std::string& sku) {
    const auto first = std::find_if_not(sku.begin(), sku.end(),
        [](unsigned char ch) { return std::isspace(ch); });
    if (first == sku.end()) {
        return "";
    }
    const auto last = std::find_if_not(sku.rbegin(), sku.rend(),
        [](unsigned char ch) { return std::isspace(ch); }).base();
    std::string normalized(first, last);
    std::transform(normalized.begin(), normalized.end(), normalized.begin(),
        [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
    return normalized;
}

bool valid_station_id(const std::string& station_id) {
    return valid_id(station_id);
}

bool valid_order_id(const std::string& order_id) {
    return valid_id(order_id);
}

int run() {
    std::cout << "Use the ROS 2 demo package for the end-to-end runtime.\n";
    return 0;
}

int print_trace(int argc, char** argv) {
    if (argc > 1 && std::string(argv[1]) == "--trace") {
        std::cout << "TRACE command is reserved for grading\n";
        return 0;
    }
    return run();
}

}  // namespace app
