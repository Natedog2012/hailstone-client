#pragma once

// Which part of a flag or banner is its cloth, where the file does not animate it (docs/graphics.md "Wind").

#include <cstdint>
#include <vector>

#include "assets/model.h"

namespace hailstone::assets {

// Mesh::cloth from the mesh's shape: 1 for the vertices of its thin upright sheets, a material at a time, and 0 for the
// rest (the bar, the pole, their cords). Empty when no material is such a sheet, or every one is: nothing then tells the
// cloth from what holds it.
std::vector<std::uint8_t> cloth_sheet(const Mesh& mesh);

} // namespace hailstone::assets
