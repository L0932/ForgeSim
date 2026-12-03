#pragma once
#include "CameraNavigationLimits.hpp"
#include <algorithm>
#include <cmath>
#include <optional>

namespace ForgeSim::Sandbox
{
    // Session-only opt-in; never rewrites the saved base speed.
    class GridPrecisionNavigation final
    {
    public:
        [[nodiscard]] bool Enabled() const noexcept { return m_Enabled; }
        void SetEnabled(bool enabled) noexcept { m_Enabled = enabled; }
        [[nodiscard]] std::optional<float> EffectiveSpeed(float baseSpeed, float cameraHeight, bool gridVisible) const
        {
            if (!m_Enabled || !gridVisible || !std::isfinite(cameraHeight)) return std::nullopt;
            const double precision = std::clamp(std::abs(static_cast<double>(cameraHeight)) * .05,
                static_cast<double>(MinimumCameraMovementSpeed), static_cast<double>(MaximumCameraMovementSpeed));
            return std::min(baseSpeed,static_cast<float>(precision));
        }
    private:
        bool m_Enabled = false;
    };
}
