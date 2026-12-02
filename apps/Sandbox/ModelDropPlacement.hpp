#pragma once
#include <ForgeSim/Renderer/Picking.hpp>
#include <glm/geometric.hpp>
#include <cmath>

namespace ForgeSim::Sandbox
{
    // Place the authored model origin on y=0. Near-horizontal, backward and
    // excessively distant intersections use a point three world units ahead.
    inline glm::vec3 ModelDropPosition(const Renderer::Ray& ray,
        const glm::vec3& cameraPosition, const glm::vec3& cameraForward)
    {
        constexpr float maximumGroundDistance = 10000.0f;
        const float directionLength = glm::length(ray.direction);
        if (std::isfinite(directionLength) && directionLength > 1e-6f)
        {
            const auto direction = ray.direction / directionLength;
            if (std::abs(direction.y) > 1e-4f)
            {
                const float distance = -ray.origin.y / direction.y;
                const auto hit = ray.origin + direction * distance;
                if (distance >= 0 && distance <= maximumGroundDistance &&
                    std::isfinite(hit.x) && std::isfinite(hit.z)) return {hit.x, 0, hit.z};
            }
        }
        return cameraPosition + glm::normalize(cameraForward) * 3.0f;
    }
}
