#pragma once

#include "SceneCameraFraming.hpp"
#include "SceneLight.hpp"
#include <cmath>
#include <optional>
#include <stdexcept>

namespace ForgeSim::Sandbox
{
    // Explicit, transient navigation mode; never serialized into scene data.
    class LightDistanceNavigation final
    {
    public:
        void Start(SceneLightId id, float baseSpeed)
        {
            if (id == InvalidSceneLightId || !std::isfinite(baseSpeed) || baseSpeed < .0001f || baseSpeed > 10000)
                throw std::invalid_argument("Distance tracking requires a light and valid base speed.");
            m_Light = id;
            m_BaseSpeed = baseSpeed;
        }
        void Reset() noexcept { m_Light.reset(); }
        [[nodiscard]] std::optional<float> EffectiveSpeed(std::optional<SceneLightId> selected,
            float manualSpeed, const glm::vec3& camera, std::optional<glm::vec3> light)
        {
            if (!m_Light || selected != m_Light || manualSpeed != m_BaseSpeed || !light)
            {
                Reset();
                return std::nullopt;
            }
            return SuggestedLightMovementSpeed(camera, *light);
        }
    private:
        std::optional<SceneLightId> m_Light;
        float m_BaseSpeed = 0;
    };
}
