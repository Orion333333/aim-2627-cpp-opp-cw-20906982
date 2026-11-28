#include "dispatch/scheduler.hpp"

#include <algorithm>
#include <cctype>
#include <stdexcept>
#include <utility>

namespace dispatch {
namespace {

bool valid_text(const std::string& text) {
    return !text.empty() &&
           !std::isspace(static_cast<unsigned char>(text.front())) &&
           !std::isspace(static_cast<unsigned char>(text.back()));
}

}  // namespace

Scheduler::Scheduler(warehouse::Inventory& inventory,
                     std::unique_ptr<DispatchPolicy> policy,
                     audit::Trace& trace)
    : inventory_(inventory), policy_(std::move(policy)), trace_(trace) {
    if (!policy_) {
        throw std::invalid_argument("dispatch policy cannot be null");
    }
}

DispatchDecision Scheduler::submit(const warehouse::Order& order) {
    if (order.quantity <= 0 || !valid_text(order.id) || !valid_text(order.sku)) {
        return {false, order.id, "", "invalid order"};
    }
    const auto candidates = inventory_.available_for(order);
    if (candidates.empty()) {
        return {false, order.id, "", "no available station"};
    }
    const auto selected = policy_->select(order, candidates);
    if (!selected) {
        return {false, order.id, "", "policy did not select a station"};
    }
    const bool is_candidate = std::any_of(
        candidates.begin(), candidates.end(),
        [&selected](const warehouse::PickStation& station) {
            return station.id == *selected;
        });
    if (!is_candidate || !inventory_.reserve(order, *selected)) {
        return {false, order.id, "", "selected station unavailable"};
    }
    trace_.append("DISPATCH " + order.id + " " + *selected);
    return {true, order.id, *selected, "accepted"};
}

std::vector<DispatchDecision> Scheduler::submit_all(
    const std::vector<warehouse::Order>& orders) {
    std::vector<DispatchDecision> decisions;
    decisions.reserve(orders.size());
    for (const auto& order : orders) {
        decisions.push_back(submit(order));
    }
    return decisions;
}

bool Scheduler::complete(const std::string& station_id,
                         const std::string& order_id,
                         std::string& failure_reason) {
    if (!valid_text(station_id) || !valid_text(order_id)) {
        failure_reason = "invalid station or order id";
        return false;
    }
    const auto station = inventory_.station(station_id);
    if (!station) {
        failure_reason = "unknown station";
        return false;
    }
    if (station->robot_state != warehouse::RobotState::busy) {
        failure_reason = "station is not busy";
        return false;
    }
    if (station->current_order_id != order_id) {
        failure_reason = "order does not match station";
        return false;
    }
    if (!inventory_.finish(station_id, order_id)) {
        failure_reason = "completion failed";
        return false;
    }
    trace_.append("COMPLETE " + order_id + " " + station_id);
    failure_reason.clear();
    return true;
}

const warehouse::Inventory& Scheduler::inventory() const {
    return inventory_;
}

const audit::Trace& Scheduler::trace() const {
    return trace_;
}

}  // namespace dispatch
