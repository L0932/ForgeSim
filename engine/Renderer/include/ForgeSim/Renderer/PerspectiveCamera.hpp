#pragma once

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <glm/geometric.hpp>

namespace ForgeSim::Renderer
{
	class PerspectiveCamera final
	{
	public:
		PerspectiveCamera(
			const glm::vec3& position,
			const glm::vec3& target,
			const glm::vec3& up,
			float verticalFiedOfViewRadians,
			float nearClippingPlane,
			float farClippingPlane
		);

		[[nodiscard]] glm::mat4 ViewMatrix() const;

		[[nodiscard]] glm::mat4 ProjectionMatrix(
			float aspectRatio) const;

		[[nodiscard]] const glm::vec3& Position() const noexcept;
        [[nodiscard]] glm::dvec3 PrecisePosition() const noexcept
        { return glm::dvec3{m_Position} + m_TranslationRemainder; }
		[[nodiscard]] glm::vec3 ForwardDirection() const;
		[[nodiscard]] glm::vec3 RightDirection() const;
		[[nodiscard]] glm::vec3 UpDirection() const noexcept;

		[[nodiscard]] float VerticalFieldOfViewRadians() const noexcept;
		[[nodiscard]] float NearClippingPlane() const noexcept;
		[[nodiscard]] float FarClippingPlane() const noexcept;

		void Translate(
			const glm::vec3& displacement) noexcept;

		void Rotate(
			float yawDeltaRadians,
			float pitchDeltaRadians) noexcept;

	private:
		glm::vec3 m_Position;
		glm::vec3 m_Target;
		glm::vec3 m_Up;
        glm::dvec3 m_TranslationRemainder{0};

		float m_VerticalFieldOfViewRadians;
		float m_NearClippingPlane;
		float m_FarClippingPlane;
	};
}