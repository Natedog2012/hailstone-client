#include "assets/cloth_sheet.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>

namespace hailstone::assets {

namespace {

struct Extent {
    float along = 0.0f, across = 0.0f, height = 0.0f; // along: the longer level axis
};

Extent extent(const Mesh& mesh, const std::vector<std::uint32_t>& vertices) {
    glm::vec2 middle(0.0f);
    for (const std::uint32_t v : vertices) middle += glm::vec2(mesh.vertices[v].position);
    middle /= static_cast<float>(vertices.size());
    float xx = 0.0f, yy = 0.0f, xy = 0.0f;
    for (const std::uint32_t v : vertices) {
        const glm::vec2 d = glm::vec2(mesh.vertices[v].position) - middle;
        xx += d.x * d.x;
        yy += d.y * d.y;
        xy += d.x * d.y;
    }
    const float angle = 0.5f * std::atan2(2.0f * xy, xx - yy);
    const glm::vec2 axis(std::cos(angle), std::sin(angle));
    glm::vec3 low(std::numeric_limits<float>::max()), high(std::numeric_limits<float>::lowest());
    for (const std::uint32_t v : vertices) {
        const glm::vec3& p = mesh.vertices[v].position;
        const glm::vec3 at(glm::dot(glm::vec2(p), axis), axis.x * p.y - axis.y * p.x, p.z);
        low = glm::min(low, at);
        high = glm::max(high, at);
    }
    return {high.x - low.x, high.y - low.y, high.z - low.z};
}

} // namespace

std::vector<std::uint8_t> cloth_sheet(const Mesh& mesh) {
    // Each drawn material's vertices.
    std::vector<std::vector<std::uint32_t>> used(mesh.materials.size());
    for (const auto& part : mesh.parts) {
        if (part.material >= used.size() || std::size_t{part.first_index} + part.index_count > mesh.indices.size()) return {};
        if (mesh.materials[part.material].blend == BlendMode::Invisible) continue;
        for (std::uint32_t i = 0; i < part.index_count; ++i) {
            const std::uint32_t v = mesh.indices[part.first_index + i];
            if (v >= mesh.vertices.size()) return {};
            used[part.material].push_back(v);
        }
    }
    // The game's cloths are up to 0.15 of their width thick (some sag), and at least 0.43 of it high. Its bars are lower,
    // or as deep as they are high.
    std::vector<float> width(used.size(), 0.0f); // a sheet's; 0 for the rest
    float widest = 0.0f;
    bool holder = false;
    for (std::size_t m = 0; m < used.size(); ++m) {
        auto& vertices = used[m];
        if (vertices.empty()) continue;
        std::sort(vertices.begin(), vertices.end());
        vertices.erase(std::unique(vertices.begin(), vertices.end()), vertices.end());
        const Extent e = extent(mesh, vertices);
        if (e.along > 0.0f && e.across < 0.2f * e.along && e.height > 0.35f * e.along) {
            width[m] = e.along;
            widest = std::max(widest, e.along);
        } else {
            holder = true;
        }
    }
    if (!(widest > 0.0f) || !holder) return {};
    std::vector<std::uint8_t> cloth(mesh.vertices.size(), 0);
    // The small flat caps at a bar's ends are sheets by shape too: part of what holds the cloth.
    const auto is_cloth = [&](std::size_t m) { return width[m] >= 0.5f * widest; };
    for (std::size_t m = 0; m < used.size(); ++m)
        if (is_cloth(m))
            for (const std::uint32_t v : used[m]) cloth[v] = 1;
    for (std::size_t m = 0; m < used.size(); ++m)
        if (!is_cloth(m))
            for (const std::uint32_t v : used[m]) cloth[v] = 0;
    return cloth;
}

} // namespace hailstone::assets
