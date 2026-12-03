#pragma once

#include "SceneCameraFraming.hpp"
#include "SceneSelection.hpp"
#include <algorithm>
#include <cmath>
#include <optional>

namespace ForgeSim::Sandbox
{
    // Temporary F-focus navigation; saved/manual speed remains independent.
    class FocusDistanceNavigation final
    {
    public:
        [[nodiscard]] bool Enabled() const noexcept { return m_Enabled; }
        void SetEnabled(bool enabled) noexcept
        {
            m_Enabled = enabled;
            if (!enabled) Reset();
        }
        // The second F press ends adaptation even if flying discarded the return view.
        [[nodiscard]] bool EndOnFocusPress() noexcept
        {
            const bool active = m_Target.has_value();
            Reset();
            return active;
        }
        void Start(const SceneSelection& selection, float baseSpeed)
        {
            if (!m_Enabled) return;
            m_Target = Identify(selection);
            m_BaseSpeed = baseSpeed;
        }
        void Reset() noexcept { m_Target.reset(); }
        [[nodiscard]] std::optional<float> EffectiveSpeed(const SceneSelection& selection,
            float manualSpeed, const glm::vec3& camera,
            const std::optional<Renderer::AxisAlignedBoundingBox>& bounds)
        {
            if (!m_Target || *m_Target != Identify(selection) || manualSpeed != m_BaseSpeed || !bounds)
            {
                Reset();
                return std::nullopt;
            }
            // Distance to the box surface supports close inspection of large models.
            // A scale-relative floor keeps navigation usable on/inside the bounds.
            double distanceSquared = 0, extent = 0;
            for (int axis = 0; axis < 3; ++axis)
            {
                const double low = bounds->minimum[axis], high = bounds->maximum[axis];
                const double value = camera[axis];
                if (!std::isfinite(low) || !std::isfinite(high) || low > high || !std::isfinite(value))
                { Reset(); return std::nullopt; }
                const double delta = std::max({low - value, value - high, 0.0});
                distanceSquared += delta * delta;
                extent = std::max(extent, high - low);
            }
            return static_cast<float>(std::clamp(
                .5 * std::max(std::sqrt(distanceSquared), extent * .02),
                static_cast<double>(MinimumCameraMovementSpeed), static_cast<double>(MaximumCameraMovementSpeed)));
        }
    private:
        struct Target
        {
            std::vector<SandboxObjectId> objects;
            std::optional<SceneLightId> light;
            std::optional<SandboxObjectId> nodeOwner;
            std::optional<std::size_t> nodeIndex;
            std::string modelReference;
            bool operator==(const Target&) const = default;
        };
        static Target Identify(const SceneSelection& selection)
        {
            Target target;
            const auto ids = selection.SelectedObjectIds();
            target.objects.assign(ids.begin(), ids.end());
            std::sort(target.objects.begin(), target.objects.end());
            target.light = selection.SelectedLightId();
            if (const auto& node = selection.SelectedNode())
            {
                target.nodeOwner = node->objectId;
                target.nodeIndex = node->nodeIndex;
                target.modelReference = node->modelReference;
            }
            return target;
        }
        std::optional<Target> m_Target;
        float m_BaseSpeed = 0;
        bool m_Enabled = true;
    };
}
