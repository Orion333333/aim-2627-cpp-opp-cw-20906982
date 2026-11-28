#include "warehouse/domain.hpp"

#include <cctype>
#include <stdexcept>

namespace warehouse {
namespace {

bool valid_text(const std::string& text) {
    return !text.empty() &&
           !std::isspace(static_cast<unsigned char>(text.front())) &&
           !std::isspace(static_cast<unsigned char>(text.back()));
}

bool valid_order(const Order& order) {
    return order.quantity > 0 && valid_text(order.id) && valid_text(order.sku);
}

}  // namespace

void Inventory::add_station(const std::string& station_id, int stock) {
    if (!valid_text(station_id) || stock < 0) {
        throw std::invalid_argument("station requires a valid id and nonnegative stock");
    }
    if (stations_.find(station_id) != stations_.end()) {
        throw std::invalid_argument("station already exists: " + station_id);
    }
    stations_.emplace(station_id,
                      PickStation{station_id, stock, RobotState::idle, ""});
}

std::optional<PickStation> Inventory::station(
    const std::string& station_id) const {
    const auto found = stations_.find(station_id);
    if (found == stations_.end()) {
        return std::nullopt;
    }
    return found->second;
}

std::vector<PickStation> Inventory::stations() const {
    std::vector<PickStation> result;
    result.reserve(stations_.size());
    for (const auto& entry : stations_) {
        result.push_back(entry.second);
    }
    return result;
}

std::vector<PickStation> Inventory::available_for(const Order& order) const {
    std::vector<PickStation> result;
    if (!valid_order(order)) {
        return result;
    }
    for (const auto& entry : stations_) {
        const auto& station = entry.second;
        if (station.robot_state == RobotState::idle &&
            station.stock >= order.quantity) {
            result.push_back(station);
        }
    }
    return result;
}

bool Inventory::reserve(const Order& order, const std::string& station_id) {
    if (!valid_order(order)) {
        return false;
    }
    const auto found = stations_.find(station_id);
    if (found == stations_.end()) {
        return false;
    }
    auto& station = found->second;
    if (station.robot_state != RobotState::idle ||
        station.stock < order.quantity) {
        return false;
    }

    // Validate everything before changing this station. String assignment is
    // the only potentially allocating update, so perform it before subtraction.
    station.current_order_id = order.id;
    station.stock -= order.quantity;
    station.robot_state = RobotState::busy;
    return true;
}

bool Inventory::finish(const std::string& station_id,
                       const std::string& order_id) {
    const auto found = stations_.find(station_id);
    if (found == stations_.end()) {
        return false;
    }
    auto& station = found->second;
    if (station.robot_state != RobotState::busy ||
        station.current_order_id != order_id) {
        return false;
    }
    station.current_order_id.clear();
    station.robot_state = RobotState::idle;
    return true;
}

}  // namespace warehouse
