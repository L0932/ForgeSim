#pragma once

#include "SceneBounds.hpp"
#include "SceneSelection.hpp"
#include "SceneHierarchyTransforms.hpp"
#include <functional>
#include <unordered_set>
#include <algorithm>
#include <cmath>
#include <optional>
#include <glm/geometric.hpp>

namespace ForgeSim::Sandbox
{
    [[nodiscard]] inline std::optional<Renderer::AxisAlignedBoundingBox> SelectionFocusBounds(
        std::span<const SandboxObject> objects, const SceneLightingView& lights,
        const SceneSelection& selection, const Renderer::AxisAlignedBoundingBox& fallbackModelBounds,
        const std::function<bool(SandboxObjectId)>& isVisible = {})
    {
        if (!selection.SelectedObjectIds().empty())
        {
            std::optional<Renderer::AxisAlignedBoundingBox> combined;
            std::optional<Renderer::AxisAlignedBoundingBox> groupPivots;
            std::unordered_set<SandboxObjectId> selectedSubtrees;
            const auto extend = [](auto& target, const Renderer::AxisAlignedBoundingBox& bounds)
            {
                if (!target) target = bounds;
                else
                {
                    target->minimum = glm::min(target->minimum, bounds.minimum);
                    target->maximum = glm::max(target->maximum, bounds.maximum);
                }
            };
            const bool hasHierarchy = std::ranges::any_of(objects, [](const auto& object) { return object.parentId.has_value(); });
            const auto addObject = [&](const SandboxObject& object, const SandboxObject* parent)
            {
                const bool selected = selection.IsObjectSelected(object.id);
                if (!selected && !(parent && selectedSubtrees.contains(parent->id))) return;
                if (hasHierarchy) selectedSubtrees.insert(object.id);
                if (object.modelPath == EmptyGroupReference)
                {
                    if (selected)
                    {
                        const glm::vec3 pivot{object.parentWorld * glm::vec4{object.transform.position, 1.0f}};
                        extend(groupPivots, {pivot, pivot});
                    }
                    return;
                }
                if (selected || !isVisible || isVisible(object.id))
                    extend(combined, CalculateSceneBounds(std::span<const SandboxObject>{&object, 1}, fallbackModelBounds));
            };
            if (hasHierarchy) VisitSceneParents(objects, addObject);
            else for (const auto& object : objects) addObject(object, nullptr);
            return combined ? combined : groupPivots;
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
