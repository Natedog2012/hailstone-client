#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace hailstone::game {

class Inventory;

struct TemporaryItem {
    std::string name;
    std::string location;
    std::uint32_t quantity = 1;
    std::uint32_t icon = 0;

    bool operator==(const TemporaryItem&) const = default;
};

// Hailstone's camp warning. Each temporary stack or socketed augment has its own row.
std::vector<TemporaryItem> temporary_items(const Inventory& inventory);

} // namespace hailstone::game
