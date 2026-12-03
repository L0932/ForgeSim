#pragma once
#include "CameraNavigationLimits.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace ForgeSim::Sandbox
{
    // Session-only adaptation; never rewrites the saved base speed.
    class GridPrecisionNavigation final
    {
    public:
        [[nodiscard]] bool Enabled() const noexcept { return m_Enabled; }
        void SetEnabled(bool enabled) noexcept { m_Enabled = enabled; }
        [[nodiscard]] std::optional<float> EffectiveSpeed(float baseSpeed, double viewScale, bool gridVisible) const
        {
            if (!m_Enabled || !gridVisible || !std::isfinite(viewScale) || viewScale < 0 ||
                !std::isfinite(baseSpeed) || baseSpeed < MinimumCameraMovementSpeed)
                return std::nullopt;
            if (viewScale >= .1) return baseSpeed;
            const auto bounded = [baseSpeed](double value)
            {
                return static_cast<float>(std::clamp(value,
                    static_cast<double>(MinimumCameraMovementSpeed), static_cast<double>(baseSpeed)));
            };
            if (viewScale <= 1e-6)
                return bounded(.0000005 * std::pow(viewScale / 1e-6, 2));

            // Guide points shape a monotone C1 curve in log-scale/log-speed space.
            // They are not discrete speed bands. The normal-speed endpoint is flat.
            constexpr std::array<double,5> scale{1e-6,1e-5,.001,.01,.1};
            const std::array<double,5> speed{.0000005,.00001,.002,.03,baseSpeed};
            std::array<double,5> x{},y{},slope{};
            std::array<double,4> h{},delta{};
            for (std::size_t i=0;i<scale.size();++i)
            {
                x[i]=std::log(scale[i]);
                y[i]=std::log(std::min(static_cast<double>(baseSpeed),speed[i]));
                if (i>0) { h[i-1]=x[i]-x[i-1];delta[i-1]=(y[i]-y[i-1])/h[i-1]; }
            }
            slope[0]=std::min(2.0,3*delta[0]);
            slope[4]=0;
            for (std::size_t i=1;i<4;++i)
            {
                if (delta[i-1]<=0 || delta[i]<=0) slope[i]=0;
                else
                {
                    const double w1=2*h[i]+h[i-1],w2=h[i]+2*h[i-1];
                    slope[i]=(w1+w2)/(w1/delta[i-1]+w2/delta[i]);
                }
            }
            const double logScale=std::log(viewScale);
            for (std::size_t i=0;i<4;++i)
            {
                if (logScale>x[i+1]) continue;
                const double t=std::clamp((logScale-x[i])/h[i],0.0,1.0);
                const double t2=t*t,t3=t2*t;
                const double value=(2*t3-3*t2+1)*y[i]+(t3-2*t2+t)*h[i]*slope[i]+
                    (-2*t3+3*t2)*y[i+1]+(t3-t2)*h[i]*slope[i+1];
                return bounded(std::exp(value));
            }
            return baseSpeed;
        }
    private:
        bool m_Enabled = true;
    };
}
