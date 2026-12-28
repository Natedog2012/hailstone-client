#include "game/camp_warning.h"

#include <format>

#include "game/augments.h"
#include "game/inventory.h"

namespace hailstone::game {

namespace {

// Keep the path on the call stack. Only an item marked Temporary needs a location string.
struct CarriedItem {
    const net::Item& item;
    int index;
    const CarriedItem* parent = nullptr;

    std::string location() const {
        if (!parent) return net::possessions_slot_name(index);
        const auto& host = parent->item;
        return std::format("{} · {} · {} {}", parent->location(), host.name, host.is_bag() ? "Slot" : "Socket", index + 1);
    }

    void collect(std::vector<TemporaryItem>& rows) const {
        // The item display rolls up the flags of all children, including augments. List the actual child here.
        if (item.no_rent == 0)
            rows.push_back({item.name, location(), item.stackable() ? item.stack_count : 1, item_icon(item)});
        for (const auto& child : item.contents)
            CarriedItem{child.item, static_cast<int>(child.index), this}.collect(rows);
    }
};

} // namespace

std::vector<TemporaryItem> temporary_items(const Inventory& inventory) {
    std::vector<TemporaryItem> rows;
    for (std::int16_t slot = net::kSlotCharm; slot <= net::kSlotCursor; ++slot) {
        if (const auto* top = inventory.at(net::ItemSlot::possessions(slot))) CarriedItem{*top, slot}.collect(rows);
    }
    return rows;
}

} // namespace hailstone::game
