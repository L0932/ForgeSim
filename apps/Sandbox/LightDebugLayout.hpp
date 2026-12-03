#pragma once

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <optional>
#include <limits>
#include <glm/mat4x4.hpp>
#include <glm/vec4.hpp>

#include <glm/vec3.hpp>

#include <ForgeSim/Renderer/Bounds.hpp>

namespace ForgeSim::Sandbox
{
    struct LightMarkerLayout
    {
        float directionalLength;
        float markerSize;
        float pickRadius;
    };

    // Build geometry around its own origin, avoiding tiny offsets added to world coordinates.
    [[nodiscard]] inline glm::mat4 LightMarkerView(const glm::vec3& anchor,
        const glm::mat4& view, const glm::vec3& cameraPosition)
    {
        glm::dmat4 relative{view};
        relative[3] = glm::dvec4{glm::dmat3{view} *
            (glm::dvec3{anchor} - glm::dvec3{cameraPosition}), 1.0};
        return glm::mat4{relative};
    }

    // Nominal logical-pixel dimensions at the light origin's camera depth.
    // The cross and its picking sphere share the same world-space radius.
    // No model/scene bounds participate. A zero-height, behind-camera or far-clipped origin has no marker.
    [[nodiscard]] inline std::optional<LightMarkerLayout> CalculateLightMarkerLayout(
        const glm::vec3& position, const glm::mat4& view,
        const glm::mat4& projection, float viewportLogicalHeight,
        std::optional<glm::vec3> cameraPosition = std::nullopt)
    {
        if (!std::isfinite(viewportLogicalHeight) || viewportLogicalHeight <= 0) return std::nullopt;
        const auto eye = cameraPosition
            ? glm::dvec4{LightMarkerView(position, view, *cameraPosition)[3]}
            : glm::dmat4{view} * glm::dvec4{position, 1};
        const auto clip = glm::dmat4{projection} * eye;
        const double depth = -eye.z;
        const double verticalScale = std::abs(static_cast<double>(projection[1][1]));
        if (!std::isfinite(depth) || !std::isfinite(verticalScale) || depth <= 0 || verticalScale <= 0 ||
            !std::isfinite(clip.x) || !std::isfinite(clip.y) || !std::isfinite(clip.z) || !std::isfinite(clip.w) ||
            clip.w <= 0 || clip.z > clip.w) return std::nullopt;
        // Keep very short/wide-FOV viewports from stretching the guide through
        // the camera plane. Ordinary viewports retain 96/12 logical-pixel sizing.
        const double unitsPerPixel = std::min(2.0 * depth / (verticalScale * viewportLogicalHeight),
            depth / (96.0 * 2.0));
        if (!std::isfinite(unitsPerPixel) || unitsPerPixel <= 0 ||
            unitsPerPixel * 96.0 > std::numeric_limits<float>::max()) return std::nullopt;
        const float marker = static_cast<float>(unitsPerPixel * 12.0);
        if (marker <= 0) return std::nullopt;
        return LightMarkerLayout{static_cast<float>(unitsPerPixel * 96.0), marker, marker};
    }

    // Suggested placement for the initial light only. Display/picking never use asset bounds.
    [[nodiscard]] inline glm::vec3 CalculateInitialLightAnchor(
        const Renderer::AxisAlignedBoundingBox& modelBounds)
    {
        const glm::vec3 extent =
            modelBounds.maximum - modelBounds.minimum;

        const glm::vec3 center =
            modelBounds.minimum * 0.5f +
            modelBounds.maximum * 0.5f;

        const auto isFinite =
            [](const glm::vec3& value)
            {
                return
                    std::isfinite(value.x) &&
                    std::isfinite(value.y) &&
                    std::isfinite(value.z);
            };

        if (!isFinite(extent) ||
            !isFinite(center) ||
            extent.x < 0.0f ||
            extent.y < 0.0f ||
            extent.z < 0.0f)
        {
            throw std::invalid_argument(
                "Light debug layout requires finite, ordered bounds.");
        }

        const float characteristicSize =
            std::max({
                extent.x,
                extent.y,
                extent.z,
                0.001f
                });

        const glm::vec3 directionalAnchor =
            center +
            glm::vec3{
                0.0f,
                extent.y * 0.5f + characteristicSize * 0.35f,
                0.0f
        };

        if (!isFinite(directionalAnchor))
        {
            throw std::invalid_argument(
                "Light debug anchor exceeds the supported numeric range.");
        }

        return directionalAnchor;
    }
}