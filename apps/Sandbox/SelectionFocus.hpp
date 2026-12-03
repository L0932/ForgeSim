#pragma once

#include "SceneBounds.hpp"
#include "SceneSelection.hpp"
#include <algorithm>
#include <cmath>
#include <optional>
#include <glm/geometric.hpp>

namespace ForgeSim::Sandbox
{
    [[nodiscard]] inline std::optional<Renderer::AxisAlignedBoundingBox> SelectionFocusBounds(
        std::span<const SandboxObject> objects, const SceneLightingView& lights,
        const SceneSelection& selection, const Renderer::AxisAlignedBoundingBox& fallbackModelBounds)
    {
        if (!selection.SelectedObjectIds().empty())
        {
            std::optional<Renderer::AxisAlignedBoundingBox> combined;
            for (const auto& object : objects)
            {
                if (!selection.IsObjectSelected(object.id)) continue;
                const auto bounds = CalculateSceneBounds(std::span<const SandboxObject>{&object, 1}, fallbackModelBounds);
                if (!combined) combined = bounds;
                else
                {
                    combined->minimum = glm::min(combined->minimum, bounds.minimum);
                    combined->maximum = glm::max(combined->maximum, bounds.maximum);
                }
            }
            return combined;
        }
        const auto id = selection.SelectedLightId();
        if (!id || *id == InvalidSceneLightId) return std::nullopt;
        // A directional light has no physical influence radius. Focus a fixed
        // half-meter neighborhood around its editor anchor, independent of assets.
        constexpr float directionalRadius = 0.25f;
        const auto aroundLight = [&](const glm::vec3& position, float radius)
        {
            return Renderer::AxisAlignedBoundingBox{position - glm::vec3{radius}, position + glm::vec3{radius}};
        };
        if (lights.directionalLight.id == *id)
            return aroundLight(lights.directionalLight.position, directionalRadius);
        const auto focusLocalLight = [&](const auto& light)
        {
            const float radius = std::clamp(light.range * 0.1f, 0.0001f, 10.0f);
            return aroundLight(light.position, radius);
        };
        for (const auto& light : lights.pointLights)
            if (light.id == *id) return focusLocalLight(light);
        for (const auto& light : lights.spotLights)
            if (light.id == *id) return focusLocalLight(light);
        return std::nullopt;
    }
}
