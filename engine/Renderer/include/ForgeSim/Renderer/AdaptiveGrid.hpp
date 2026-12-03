#pragma once

#include <ForgeSim/Renderer/DebugGeometry.hpp>
#include <cstdint>
#include <optional>

namespace ForgeSim::Renderer
{
    struct AdaptiveGridLayout
    {
        double spacing = 1;
        std::int64_t centerLineX = 0;
        std::int64_t centerLineZ = 0;
        int halfLineCount = 40;
        bool operator==(const AdaptiveGridLayout&) const = default;
    };

    // Y=0 visualization only. Invalid/unsupported views yield no grid.
    [[nodiscard]] std::optional<AdaptiveGridLayout> CalculateAdaptiveGridLayout(
        const glm::vec3& cameraPosition, const glm::vec3& forwardDirection,
        double verticalProjectionScale, double aspectRatio,
        double viewportLogicalHeight,
        const std::optional<AdaptiveGridLayout>& previous = std::nullopt);

    // Vertices are local to the snapped grid anchor, avoiding world-coordinate jitter.
    [[nodiscard]] std::vector<DebugLineVertex> CreateAdaptiveGridLines(const AdaptiveGridLayout& layout);
    [[nodiscard]] glm::mat4 CreateAdaptiveGridView(const AdaptiveGridLayout& layout,
        const glm::mat4& view, const glm::vec3& cameraPosition);
}
