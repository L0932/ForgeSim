#include "SceneBounds.hpp"

#include <cmath>
#include <limits>
#include <stdexcept>

#include <glm/common.hpp>
#include <glm/vec4.hpp>

namespace ForgeSim::Sandbox
{
    namespace
    {
        [[nodiscard]] bool IsFinite(const glm::vec3& value)
        {
            return std::isfinite(value.x) &&
                std::isfinite(value.y) &&
                std::isfinite(value.z);
        }
    }

    glm::dvec3 BoundsDimensionsMeters(const Renderer::AxisAlignedBoundingBox& bounds)
    {
        if (!IsFinite(bounds.minimum) || !IsFinite(bounds.maximum) ||
            bounds.minimum.x > bounds.maximum.x || bounds.minimum.y > bounds.maximum.y ||
            bounds.minimum.z > bounds.maximum.z)
            throw std::invalid_argument("Dimensions require finite, ordered bounds.");
        return glm::dvec3{bounds.maximum} - glm::dvec3{bounds.minimum};
    }

    Renderer::AxisAlignedBoundingBox CalculateSceneBounds(
        std::span<const SandboxObject> objects,
        const Renderer::AxisAlignedBoundingBox& modelBounds)
    {
        if (!IsFinite(modelBounds.minimum) ||
            !IsFinite(modelBounds.maximum) ||
            modelBounds.minimum.x > modelBounds.maximum.x ||
            modelBounds.minimum.y > modelBounds.maximum.y ||
            modelBounds.minimum.z > modelBounds.maximum.z)
        {
            throw std::invalid_argument(
                "Cannot frame invalid model bounds.");
        }

        if (objects.empty())
        {
            return modelBounds;
        }

        glm::vec3 minimum{
            std::numeric_limits<float>::max()
        };

        glm::vec3 maximum{
            std::numeric_limits<float>::lowest()
        };

        for (const SandboxObject& object : objects)
        {
            const glm::mat4 matrix = object.transform.ModelMatrix();
            const auto& bounds = object.localBounds.value_or(modelBounds);

            // Transform all eight corners. Transforming only minimum
            // and maximum is incorrect for rotation and negative scale.
            for (unsigned int corner = 0; corner < 8; ++corner)
            {
                const glm::vec3 local{
                    (corner & 1u) != 0
                        ? bounds.maximum.x
                        : bounds.minimum.x,

                    (corner & 2u) != 0
                        ? bounds.maximum.y
                        : bounds.minimum.y,

                    (corner & 4u) != 0
                        ? bounds.maximum.z
                        : bounds.minimum.z
                };

                const glm::vec3 world{
                    matrix * glm::vec4{ local, 1.0f }
                };

                if (!IsFinite(world))
                {
                    throw std::invalid_argument(
                        "Object transform produced non-finite "
                        "scene bounds.");
                }

                minimum = glm::min(minimum, world);
                maximum = glm::max(maximum, world);
            }
        }

        return Renderer::AxisAlignedBoundingBox{
            .minimum = minimum,
            .maximum = maximum
        };
    }
}