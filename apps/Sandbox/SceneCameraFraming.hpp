#pragma once

#include "FreeCameraController.hpp"
#include <optional>

#include <ForgeSim/Renderer/Bounds.hpp>
#include <ForgeSim/Renderer/PerspectiveCamera.hpp>

namespace ForgeSim::Sandbox
{
    struct SceneCameraFraming
    {
        Renderer::PerspectiveCamera camera;
        FreeCameraController controller;
    };

    [[nodiscard]] SceneCameraFraming CreateEmptySceneCameraFraming(float aspectRatio);

    // Explicit convenience command: traverse the longest selection extent in
    // roughly two seconds. Never called automatically during framing/import.
    [[nodiscard]] float SuggestedCameraMovementSpeed(
        const Renderer::AxisAlignedBoundingBox& selectionBounds);

    // Light markers have no useful world-size extent: use camera distance instead.
    [[nodiscard]] float SuggestedLightMovementSpeed(
        const glm::vec3& cameraPosition, const glm::vec3& lightPosition);

    // Restore navigation independently of the saved camera pose.
    [[nodiscard]] FreeCameraController CreateSceneCameraController(
        const Renderer::AxisAlignedBoundingBox& bounds,
        std::optional<float> savedMovementSpeed = std::nullopt);

    // Fit the selected bounds in the current view; clipping still covers the scene.
    [[nodiscard]] Renderer::PerspectiveCamera CreateSelectionFocusCamera(
        const Renderer::AxisAlignedBoundingBox& selectionBounds,
        const Renderer::AxisAlignedBoundingBox& sceneBounds,
        const Renderer::PerspectiveCamera& currentCamera,
        float aspectRatio);

    [[nodiscard]] SceneCameraFraming CreateSceneCameraFraming(
        const Renderer::AxisAlignedBoundingBox& bounds,
        float aspectRatio);
}