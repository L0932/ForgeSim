#pragma once

#include "SandboxObject.hpp"

#include <span>

#include <ForgeSim/Renderer/Bounds.hpp>

namespace ForgeSim::Sandbox
{
    // Read-only diagnostics: double subtraction avoids overflow in large finite boxes.
    // Axis-aligned extents, not oriented mesh dimensions. One world unit is one meter.
    [[nodiscard]] glm::dvec3 BoundsDimensionsMeters(
        const Renderer::AxisAlignedBoundingBox& bounds);

    // Each object uses its loaded model bounds, with a fallback for unloaded objects.
    // Empty scenes return the supplied model bounds.
    [[nodiscard]] Renderer::AxisAlignedBoundingBox
        CalculateSceneBounds(
            std::span<const SandboxObject> objects,
            const Renderer::AxisAlignedBoundingBox& modelBounds);
}