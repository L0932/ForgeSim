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
        float transition = 0;
        double fadeDistance = 1;
        double fadeCenterX = 0;
        double fadeCenterZ = 0;
        double navigationScale = 0; // Continuous view scale, independent of grid refinement limits.
        bool operator==(const AdaptiveGridLayout&) const = default;
        [[nodiscard]] bool SameGeometry(const AdaptiveGridLayout& other) const noexcept
        {
            return spacing == other.spacing && centerLineX == other.centerLineX &&
                centerLineZ == other.centerLineZ && halfLineCount == other.halfLineCount;
        }
    };

    enum class GridLineLayer { Minor, Major, Coarse, Axes, All };
    struct AdaptiveGridWeights { float minor; float major; float coarse; };
    [[nodiscard]] AdaptiveGridWeights CalculateAdaptiveGridWeights(float transition);

    // Y=0 visualization only. Invalid/unsupported views yield no grid.
    [[nodiscard]] std::optional<AdaptiveGridLayout> CalculateAdaptiveGridLayout(
        const glm::dvec3& cameraPosition, const glm::vec3& forwardDirection,
        double verticalProjectionScale, double aspectRatio,
        double viewportLogicalHeight,
        const std::optional<AdaptiveGridLayout>& previous = std::nullopt);

    // Vertices are local to the snapped grid anchor, avoiding world-coordinate jitter.
    [[nodiscard]] std::vector<DebugLineVertex> CreateAdaptiveGridLines(const AdaptiveGridLayout& layout,
        GridLineLayer layer = GridLineLayer::All);
    // Grid-only depth range; does not change the scene camera or mesh projection.
    [[nodiscard]] glm::mat4 CreateAdaptiveGridProjection(const AdaptiveGridLayout& layout,
        const glm::mat4& sceneProjection, const glm::dvec3& cameraPosition);
    [[nodiscard]] glm::mat4 CreateAdaptiveGridView(const AdaptiveGridLayout& layout,
        const glm::mat4& view, const glm::dvec3& cameraPosition);
}
