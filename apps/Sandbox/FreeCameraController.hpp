#pragma once

#include <optional>
#include "CameraNavigationLimits.hpp"

#include <ForgeSim/Platform/InputState.hpp>
#include <ForgeSim/Renderer/PerspectiveCamera.hpp>

namespace ForgeSim::Sandbox
{
	struct FreeCameraControllerSpecification
	{
		float movementSpeed = 10.0f;
		float mouseSensitivity = 0.002f;
		float maximumDeltaSeconds = 0.1f;
	};

	class FreeCameraController final
	{
	public:
		explicit FreeCameraController(
			const FreeCameraControllerSpecification&
			specification = {}) noexcept;

		[[nodiscard]]
		std::optional<Platform::CursorMode> RequestedCursorMode(
			const Platform::InputState& input) const noexcept;

        [[nodiscard]] float MovementSpeed() const noexcept { return m_Specification.movementSpeed; }
        void SetMovementSpeed(float speed);
        // Returns true only when a finite, nonzero wheel delta changes speed.
        [[nodiscard]] bool AdjustMovementSpeed(double wheelDelta) noexcept;

		void Update(
			ForgeSim::Renderer::PerspectiveCamera& camera,
			const ForgeSim::Platform::InputState& input,
			float deltaSeconds) const;

	private:
		FreeCameraControllerSpecification m_Specification;
	};
}