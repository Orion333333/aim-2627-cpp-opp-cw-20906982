// Additional reproducible checks. The supplied tests/ directory is unchanged.
#include "app/cli.hpp"
#include "audit/trace.hpp"
#include "dispatch/policy.hpp"
#include "dispatch/scheduler.hpp"
#include "warehouse/domain.hpp"

#include <climits>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

// Exercise the real legacy class without changing its required entry point.
#define main coursework_debug_example_main
#include "../src/debug/main.cpp"
#undef main

namespace app {
namespace {

void require(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

std::string snapshot(const warehouse::Inventory& inventory,
                     const audit::Trace& trace) {
    std::ostringstream output;
    for (const auto& station : inventory.stations()) {
        output << station.id << ':' << station.stock << ':'
               << static_cast<int>(station.robot_state) << ':'
               << station.current_order_id << ';';
    }
    output << '|';
    for (const auto& event : trace.events()) {
        output << event.text << ';';
    }
    return output.str();
}

void inventory_checks() {
    warehouse::Inventory inventory;
    audit::Trace trace;
    inventory.add_station("S2", 3);
    inventory.add_station("S10", 3);
    inventory.add_station("S1", 0);
    require(inventory.stations()[0].id == "S1" &&
            inventory.stations()[1].id == "S10" &&
            inventory.stations()[2].id == "S2", "lexicographic station order");
    const auto before = snapshot(inventory, trace);
    for (const auto& id : {std::string("S2"), std::string(""),
                           std::string(" S3"), std::string("S3\t")}) {
        bool threw = false;
        try {
            inventory.add_station(id, 50);
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        require(threw && snapshot(inventory, trace) == before,
                "invalid or duplicate station leaves inventory unchanged");
    }
    bool threw = false;
    try {
        inventory.add_station("S3", -1);
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    require(threw && snapshot(inventory, trace) == before,
            "negative initial stock rejected");
    require(!inventory.station("missing"), "missing station is nullopt");
    auto copy = inventory.station("S2");
    copy->stock = -100;
    require(inventory.station("S2")->stock == 3, "station returns a copy");
    require(inventory.available_for({"O1", "SKU-A", 1})[0].id == "S10",
            "eligible stations retain lexicographic order");
    require(!inventory.reserve({"O1", "SKU-A", 4}, "S2") &&
            !inventory.reserve({"", "SKU-A", 1}, "S2") &&
            !inventory.reserve({"O1", " SKU-A", 1}, "S2") &&
            !inventory.reserve({"O1", "SKU-A", 0}, "S2") &&
            !inventory.reserve({"O1", "SKU-A", INT_MIN}, "S2") &&
            !inventory.reserve({"O1", "SKU-A", 1}, "missing"),
            "direct reserve validates every precondition");
    require(snapshot(inventory, trace) == before, "failed reserve is inert");
    require(inventory.reserve({"O1", "SKU-A", 3}, "S2"), "exact stock accepted");
    const auto busy = snapshot(inventory, trace);
    require(!inventory.reserve({"O2", "SKU-A", 1}, "S2") &&
            !inventory.finish("S2", "wrong") &&
            !inventory.finish("missing", "O1") &&
            snapshot(inventory, trace) == busy, "busy and wrong completion inert");
    require(inventory.finish("S2", "O1") &&
            inventory.station("S2")->stock == 0 &&
            inventory.station("S2")->robot_state == warehouse::RobotState::idle &&
            inventory.station("S2")->current_order_id.empty(),
            "finish releases robot without restoring stock");
    const auto finished = snapshot(inventory, trace);
    require(!inventory.finish("S2", "O1") &&
            snapshot(inventory, trace) == finished, "duplicate finish inert");
}

void strategy_checks() {
    warehouse::Inventory inventory;
    inventory.add_station("S2", 5);
    inventory.add_station("S1", 2);
    inventory.add_station("S3", 5);
    const warehouse::Order order{"O1", "SKU-A", 1};
    const auto candidates = inventory.available_for(order);
    const auto priority = dispatch::make_policy("priority");
    const auto stock = dispatch::make_policy("stock");
    require(priority->name() == "priority" && stock->name() == "stock",
            "policy names");
    require(priority->select(order, candidates) == std::optional<std::string>("S1") &&
            stock->select(order, candidates) == std::optional<std::string>("S2"),
            "strategy difference and stock tie break");
    require(!priority->select(order, {}) && !stock->select(order, {}),
            "empty candidate selection");
    bool threw = false;
    try {
        dispatch::make_policy("unknown");
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    require(threw, "unknown policy rejected");
}

void scheduler_checks() {
    warehouse::Inventory inventory;
    inventory.add_station("S1", 3);
    inventory.add_station("S2", 2);
    audit::Trace trace;
    dispatch::Scheduler scheduler(inventory, dispatch::make_policy("priority"), trace);
    require(scheduler.submit({"O1", "SKU-A", 1}).station_id == "S1", "first S1");
    require(scheduler.submit({"O2", "SKU-A", 1}).station_id == "S2", "busy S1 skipped");
    const auto busy = snapshot(inventory, trace);
    require(!scheduler.submit({"O3", "SKU-A", 2}).accepted &&
            snapshot(inventory, trace) == busy, "both busy rejection is inert");
    std::string failure;
    require(!scheduler.complete("S2", "O1", failure) && !failure.empty() &&
            !scheduler.complete("missing", "O1", failure) &&
            snapshot(inventory, trace) == busy, "exact station and order matching");
    require(scheduler.complete("S1", "O1", failure) && failure.empty(),
            "successful completion clears failure reason");
    const auto released = snapshot(inventory, trace);
    require(!scheduler.complete("S1", "O1", failure) &&
            !scheduler.submit({"O4", "SKU-A", 3}).accepted &&
            snapshot(inventory, trace) == released,
            "duplicate completion and insufficient stock have no side effects");
    const auto events = trace.events();
    require(events.size() == 3 && events[0].text == "DISPATCH O1 S1" &&
            events[1].text == "DISPATCH O2 S2" && events[2].text == "COMPLETE O1 S1",
            "only successful transitions are traced in order");
    auto trace_copy = trace.events();
    trace_copy.clear();
    require(trace.events().size() == 3, "trace returns a copy");
    require(&scheduler.inventory() == &inventory && &scheduler.trace() == &trace,
            "read only accessors reference original objects");
    require(scheduler.submit({"O5", "SKU-A", 2}).station_id == "S1" &&
            inventory.station("S1")->stock == 0, "reuse station with exact stock");
}

void invalid_order_and_batch_checks() {
    warehouse::Inventory inventory;
    inventory.add_station("S1", 5);
    audit::Trace trace;
    dispatch::Scheduler scheduler(inventory, dispatch::make_policy("priority"), trace);
    const auto before = snapshot(inventory, trace);
    const std::vector<warehouse::Order> invalid = {
        {"O", "SKU-A", 0}, {"O", "SKU-A", -1}, {"O", "SKU-A", INT_MIN},
        {"", "SKU-A", 1}, {" O", "SKU-A", 1}, {"O\t", "SKU-A", 1},
        {"O", "", 1}, {"O", " SKU-A", 1}, {"O", "SKU-A\n", 1},
        {"O", "SKU-A", INT_MAX}
    };
    for (const auto& order : invalid) {
        require(!scheduler.submit(order).accepted &&
                snapshot(inventory, trace) == before, "invalid order inert");
    }
    const auto decisions = scheduler.submit_all({
        {"BAD", "SKU-A", 0}, {"O1", "SKU-A", 1}, {"O2", "SKU-A", 1}});
    require(decisions.size() == 3 && !decisions[0].accepted &&
            decisions[1].accepted && !decisions[2].accepted &&
            decisions[0].order_id == "BAD" && decisions[1].order_id == "O1" &&
            decisions[2].order_id == "O2" && inventory.station("S1")->stock == 4 &&
            trace.events().size() == 1, "batch preserves input order and state");
    require(scheduler.submit_all({}).empty(), "empty batch");
    bool threw = false;
    try {
        dispatch::Scheduler invalid_scheduler(inventory, nullptr, trace);
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    require(threw, "null policy rejected");
    warehouse::Inventory large;
    large.add_station("S1", INT_MAX);
    require(large.reserve({"O1", "SKU-A", INT_MAX}, "S1") &&
            large.station("S1")->stock == 0, "integer limit subtraction");
}

class FixedPolicy final : public dispatch::DispatchPolicy {
public:
    explicit FixedPolicy(std::optional<std::string> selected)
        : selected_(std::move(selected)) {}
    std::string name() const override { return "fixed-test"; }
    std::optional<std::string> select(
        const warehouse::Order&,
        const std::vector<warehouse::PickStation>&) const override {
        return selected_;
    }
private:
    std::optional<std::string> selected_;
};

void policy_rejection_checks() {
    warehouse::Inventory inventory;
    inventory.add_station("S1", 3);
    audit::Trace trace;
    const auto before = snapshot(inventory, trace);
    dispatch::Scheduler no_selection(
        inventory, std::make_unique<FixedPolicy>(std::nullopt), trace);
    dispatch::Scheduler invalid_selection(
        inventory, std::make_unique<FixedPolicy>(std::string("missing")), trace);
    require(!no_selection.submit({"O1", "SKU-A", 1}).accepted &&
            !invalid_selection.submit({"O1", "SKU-A", 1}).accepted &&
            snapshot(inventory, trace) == before, "rejected policy selection inert");
}

void input_and_trace_checks() {
    require(app::normalize_sku(" \tsku-a\r\n") == "SKU-A" &&
            app::normalize_sku(" \t\n").empty() &&
            app::normalize_sku("").empty() &&
            app::normalize_sku("sku a") == "SKU A", "SKU normalization");
    for (const auto& id : {std::string(""), std::string(" S1"),
                           std::string("S1\t"), std::string("\n")}) {
        require(!app::valid_station_id(id) && !app::valid_order_id(id),
                "empty and boundary whitespace rejected");
    }
    require(app::valid_station_id("S10") && app::valid_order_id("order-1"),
            "valid ids");
    const std::string high_byte(1, static_cast<char>(0xff));
    require(app::normalize_sku(high_byte) == high_byte, "unsigned character handling");
    audit::Trace trace;
    trace.append("first");
    trace.append("second");
    require(trace.events()[0].text == "first" && trace.events()[1].text == "second",
            "trace insertion order");
    trace.clear();
    require(trace.events().empty(), "clear trace");
}

void legacy_checks() {
    debug::LegacyDispatcher insufficient({{"S1", 3}, {"S2", 5}});
    require(insufficient.submit("O1", 2).accepted, "legacy first order");
    require(!insufficient.submit("O2", 6).accepted &&
            insufficient.stock("S1") == 1 && insufficient.stock("S2") == 5 &&
            insufficient.busy("S1") && !insufficient.busy("S2"),
            "legacy insufficient rejection has no side effects");
    std::cout << "PASS legacy insufficient: S1=1 busy; S2=5 idle\n";
    debug::LegacyDispatcher exact({{"S1", 2}, {"S2", 5}});
    require(exact.submit("O1", 2).accepted && exact.stock("S1") == 0 &&
            exact.busy("S1"), "legacy exact stock");
    std::cout << "PASS legacy exact stock: S1=0 busy\n";
    debug::LegacyDispatcher busy({{"S1", 3}, {"S2", 5}});
    require(busy.submit("O1", 1).station_id == "S1" &&
            busy.submit("O2", 2).station_id == "S2" &&
            busy.stock("S1") == 2 && busy.stock("S2") == 3,
            "legacy busy station skipped");
    std::cout << "PASS legacy busy skip: O2->S2; S1=2; S2=3\n";
    require(!busy.submit("O3", 1).accepted && busy.stock("S1") == 2 &&
            busy.stock("S2") == 3, "legacy all busy rejection");
    debug::LegacyDispatcher invalid({{"S1", 3}, {"S2", 5}});
    for (int quantity : {0, -1, INT_MIN}) {
        require(!invalid.submit("BAD", quantity).accepted &&
                invalid.stock("S1") == 3 && invalid.stock("S2") == 5 &&
                !invalid.busy("S1") && !invalid.busy("S2"),
                "legacy invalid quantity inert");
    }
    debug::LegacyDispatcher first_idle({{"S1", 0}, {"S2", 5}});
    require(!first_idle.submit("O1", 1).accepted &&
            first_idle.stock("S2") == 5 && !first_idle.busy("S2"),
            "legacy stops at first idle station even if later stock suffices");
    require(insufficient.complete("S1") &&
            insufficient.submit("O3", 1).accepted && insufficient.stock("S1") == 0,
            "legacy dispatch after rejected order and completion");
    require(!invalid.complete("missing") && !invalid.complete("S1"),
            "legacy completion of missing or idle station");
}

}  // namespace

int verify_edge_cases() {
    inventory_checks();
    strategy_checks();
    scheduler_checks();
    invalid_order_and_batch_checks();
    policy_rejection_checks();
    input_and_trace_checks();
    legacy_checks();
    std::cout << "EDGE CHECKS PASSED (7 groups)\n";
    return 0;
}

}  // namespace app

int main() {
    try {
        return app::verify_edge_cases();
    } catch (const std::exception& error) {
        std::cerr << "EDGE CHECK FAILED: " << error.what() << '\n';
        return 1;
    }
}
