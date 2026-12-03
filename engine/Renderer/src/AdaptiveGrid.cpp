#include <ForgeSim/Renderer/AdaptiveGrid.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace ForgeSim::Renderer
{
    namespace
    {
        bool Finite(glm::dvec3 v)
        { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
        bool Valid(const AdaptiveGridLayout& layout)
        {
            return std::isfinite(layout.spacing) && layout.spacing >= 1e-6 && layout.spacing <= 1e6 &&
                layout.halfLineCount >= 1 && layout.halfLineCount <= 2048 &&
                std::abs(static_cast<double>(layout.centerLineX)) <= 1e12 &&
                std::abs(static_cast<double>(layout.centerLineZ)) <= 1e12;
        }
    }

    std::optional<AdaptiveGridLayout> CalculateAdaptiveGridLayout(
        const glm::dvec3& cameraPosition, const glm::vec3& forwardDirection,
        double verticalProjectionScale, double aspectRatio, double viewportLogicalHeight,
        const std::optional<AdaptiveGridLayout>& previous)
    {
        if (!Finite(cameraPosition) || !Finite(forwardDirection) ||
            !std::isfinite(verticalProjectionScale) || verticalProjectionScale <= 0 ||
            !std::isfinite(aspectRatio) || aspectRatio <= 0 ||
            !std::isfinite(viewportLogicalHeight) || viewportLogicalHeight <= 0)
            return std::nullopt;
        const glm::dvec3 forward{forwardDirection};
        const double length = glm::length(forward);
        if (!std::isfinite(length) || length <= 0) return std::nullopt;
        const auto direction = forward / length;
        const double altitude = std::max(std::abs(static_cast<double>(cameraPosition.y)), 1e-6);
        // Bound the horizon case: nearly parallel views must not create enormous grids.
        const double distance = altitude / std::max(std::abs(direction.y), .15);
        const double verticalSpan = 2 * distance / verticalProjectionScale;
        const double desired = std::clamp(verticalSpan * 24 / viewportLogicalHeight, 1e-6, 1e6);
        // Adjacent decades overlap continuously; do not delay a tier switch with hysteresis.
        const double level = std::log10(desired);
        const double exponent = std::floor(level);
        const double spacing = std::clamp(std::pow(10.0, exponent), 1e-6, 1e6);

        glm::dvec3 center{cameraPosition.x, 0, cameraPosition.z};
        if (direction.y * cameraPosition.y < 0)
            center += direction * distance;
        const double majorSpacing = spacing * 10;
        const double centerX = center.x / majorSpacing;
        const double centerZ = center.z / majorSpacing;
        if (!std::isfinite(centerX) || !std::isfinite(centerZ) ||
            std::abs(centerX) > 1e11 || std::abs(centerZ) > 1e11) return std::nullopt;
        auto snap = [&](double cell, std::int64_t oldLine)
        {
            if (previous && previous->spacing == spacing && oldLine % 10 == 0 &&
                std::abs(cell - static_cast<double>(oldLine) / 10) < .6)
                return oldLine;
            return static_cast<std::int64_t>(std::round(cell)) * 10;
        };
        AdaptiveGridLayout result;
        result.spacing = spacing;
        result.navigationScale = (std::abs(static_cast<double>(cameraPosition.y)) / altitude) *
            verticalSpan * 24 / viewportLogicalHeight;
        result.transition = static_cast<float>(std::clamp(level - exponent, 0.0, 1.0));
        result.fadeDistance = std::clamp(verticalSpan * std::max(1.0, aspectRatio) * 1.75, 1e-6, 1e30);
        result.fadeCenterX = center.x;
        result.fadeCenterZ = center.z;
        result.centerLineX = snap(centerX, previous ? previous->centerLineX : 0);
        result.centerLineZ = snap(centerZ, previous ? previous->centerLineZ : 0);
        const double halfCount = std::ceil(3 * verticalSpan * std::max(1.0, aspectRatio) / spacing) + 20;
        result.halfLineCount = static_cast<int>(std::clamp(halfCount, 40.0, 2048.0));
        // Round up in blocks so small view changes do not repeatedly rebuild geometry.
        result.halfLineCount = std::min(2048, ((result.halfLineCount + 19) / 20) * 20);
        if (previous && previous->spacing == spacing &&
            previous->halfLineCount >= result.halfLineCount &&
            previous->halfLineCount <= result.halfLineCount + 40)
            result.halfLineCount = previous->halfLineCount;
        // Preserve the existing vertex cap, fading before the finite patch edge even
        // when an extreme aspect/spacing combination reaches that budget.
        result.fadeDistance = std::min(result.fadeDistance,
            result.halfLineCount * result.spacing * .75);
        return result;
    }

    AdaptiveGridWeights CalculateAdaptiveGridWeights(float transition)
    {
        if (!std::isfinite(transition)) throw std::invalid_argument("Invalid grid transition.");
        const float t = std::clamp(transition, 0.0f, 1.0f);
        const float blend = t * t * (3 - 2 * t);
        return {.24f * (1 - blend), .44f * (1 - blend) + .24f * blend, .44f};
    }

    std::vector<DebugLineVertex> CreateAdaptiveGridLines(const AdaptiveGridLayout& layout, GridLineLayer layer)
    {
        if (!Valid(layout)) throw std::invalid_argument("Invalid adaptive reference grid layout.");
        constexpr glm::vec3 minor{.22f,.24f,.27f}, major{.42f,.45f,.50f};
        constexpr glm::vec3 xAxis{.9f,.2f,.2f}, zAxis{.2f,.4f,.9f};
        const float extent = static_cast<float>(layout.halfLineCount * layout.spacing);
        std::vector<DebugLineVertex> vertices;
        vertices.reserve(static_cast<std::size_t>(layout.halfLineCount * 2 + 1) * 4);
        for (int line = -layout.halfLineCount; line <= layout.halfLineCount; ++line)
        {
            const float offset = static_cast<float>(line * layout.spacing);
            const auto xIndex = layout.centerLineX + line;
            const auto zIndex = layout.centerLineZ + line;
            const auto include = [layer](std::int64_t index)
            {
                if (layer == GridLineLayer::All) return true;
                if (index == 0) return layer == GridLineLayer::Axes;
                if (layer == GridLineLayer::Axes) return false;
                if (layer == GridLineLayer::Minor) return index % 10 != 0;
                if (layer == GridLineLayer::Major) return index % 10 == 0 && index % 100 != 0;
                return index % 100 == 0;
            };
            const glm::vec3 neutral{.55f,.58f,.62f};
            const auto xColor = zIndex == 0 ? xAxis : (layer != GridLineLayer::All ? neutral :
                (zIndex % 10 == 0 ? major : minor));
            const auto zColor = xIndex == 0 ? zAxis : (layer != GridLineLayer::All ? neutral :
                (xIndex % 10 == 0 ? major : minor));
            if (include(zIndex))
            {
                vertices.push_back({{-extent,0,offset},xColor});
                vertices.push_back({{extent,0,offset},xColor});
            }
            if (include(xIndex))
            {
                vertices.push_back({{offset,0,-extent},zColor});
                vertices.push_back({{offset,0,extent},zColor});
            }
        }
        return vertices;
    }

    glm::mat4 CreateAdaptiveGridProjection(const AdaptiveGridLayout& layout,
        const glm::mat4& sceneProjection, const glm::dvec3& cameraPosition)
    {
        if (!Valid(layout) || !Finite(cameraPosition) || !std::isfinite(layout.fadeDistance) ||
            layout.fadeDistance <= 0)
            throw std::invalid_argument("Invalid adaptive grid projection.");
        // The current camera uses the conventional OpenGL perspective matrix.
        if (sceneProjection[2][3] != -1 || sceneProjection[3][3] != 0)
            return sceneProjection;
        const double a = sceneProjection[2][2], b = sceneProjection[3][2];
        const double sceneNear = b / (a - 1);
        const double sceneFar = a == -1 ? 0 : b / (a + 1);
        if (!std::isfinite(sceneNear) || sceneNear <= 0) return sceneProjection;
        const double nearPlane = std::min(sceneNear,
            std::clamp(std::abs(static_cast<double>(cameraPosition.y)) * .02, 1e-8, .05));
        const double dx = layout.fadeCenterX - cameraPosition.x;
        const double dz = layout.fadeCenterZ - cameraPosition.z;
        const double coverage = (std::hypot(dx,dz) + std::abs(static_cast<double>(cameraPosition.y)) +
            layout.fadeDistance) * 2;
        const double farPlane = std::max({std::isfinite(sceneFar) ? sceneFar : 0,
            coverage, nearPlane * 100});
        glm::mat4 result = sceneProjection;
        result[2][2] = static_cast<float>(-(farPlane + nearPlane) / (farPlane - nearPlane));
        result[3][2] = static_cast<float>(-2 * farPlane * nearPlane / (farPlane - nearPlane));
        return result;
    }

    glm::mat4 CreateAdaptiveGridView(const AdaptiveGridLayout& layout,
        const glm::mat4& view, const glm::dvec3& cameraPosition)
    {
        if (!Valid(layout) || !Finite(cameraPosition))
            throw std::invalid_argument("Invalid adaptive reference grid view.");
        const glm::dvec3 anchor{static_cast<double>(layout.centerLineX) * layout.spacing, 0,
            static_cast<double>(layout.centerLineZ) * layout.spacing};
        glm::dmat4 relative{view};
        relative[3] = glm::dvec4{glm::dmat3{view} * (anchor - glm::dvec3{cameraPosition}),1};
        return glm::mat4{relative};
    }
}
