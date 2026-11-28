#include "app/contracts.hpp"
#include "audit/trace.hpp"
#include "dispatch/policy.hpp"
#include "dispatch/scheduler.hpp"
#include "warehouse/domain.hpp"

#include <iostream>
#include <string>

namespace app {
namespace {

void print_decision(const dispatch::DispatchDecision& decision) {
    std::cout << (decision.accepted ? "ACCEPT " : "REJECT ")
              << decision.order_id;
    if (decision.accepted) {
        std::cout << ' ' << decision.station_id;
    }
    std::cout << '\n';
}

}  // namespace
}  // namespace app

int main() {
    std::cout << app::version << '\n';
    warehouse::Inventory inventory;
    inventory.add_station("S1", 3);
    inventory.add_station("S2", 2);
    audit::Trace trace;
    dispatch::Scheduler scheduler(
        inventory, dispatch::make_policy("priority"), trace);
    app::print_decision(scheduler.submit({"O1", "SKU-A", 1}));
    app::print_decision(scheduler.submit({"O2", "SKU-A", 1}));
    app::print_decision(scheduler.submit({"O3", "SKU-A", 2}));
    std::string failure;
    if (!scheduler.complete("S1", "O1", failure)) {
        std::cerr << "Completion failed: " << failure << '\n';
        return 1;
    }
    std::cout << "COMPLETE O1\n";
    app::print_decision(scheduler.submit({"O4", "SKU-A", 3}));
    for (const auto& event : scheduler.trace().events()) {
        std::cout << "TRACE " << event.text << '\n';
    }
    return 0;
}
