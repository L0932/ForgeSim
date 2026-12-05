#include "Transform.hpp"

#include <glm/ext/matrix_transform.hpp>
#ifndef GLM_ENABLE_EXPERIMENTAL
#define GLM_ENABLE_EXPERIMENTAL
#endif
#include <glm/gtx/euler_angles.hpp>

#include <cmath>

namespace ForgeSim::Sandbox
{
	glm::mat4 Transform::GizmoMatrix() const noexcept
	{
		glm::mat4 model{ 1.0f };

		model = glm::translate(
			model,
			position);

		model = glm::rotate(
			model,
			rotationRadians.x,
			glm::vec3{ 1.0f, 0.0f, 0.0f });

		model = glm::rotate(
			model,
			rotationRadians.y,
			glm::vec3{ 0.0f, 1.0f, 0.0f });

		model = glm::rotate(
			model,
			rotationRadians.z,
			glm::vec3{ 0.0f, 0.0f, 1.0f });

		model = glm::scale(
			model,
			scale);

		return model;
	}

    glm::mat4 Transform::ModelMatrix() const noexcept
    {
        return glm::translate(GizmoMatrix(), -pivot);
    }

    bool Transform::TrySetFromGizmoMatrix(const glm::mat4& matrix) noexcept
    {
        Transform candidate = *this;
        glm::mat4 axes{1.0f};
        candidate.position = glm::vec3{matrix[3]};
        for (int axis = 0; axis < 3; ++axis)
        {
            candidate.scale[axis] = glm::length(glm::vec3{matrix[axis]});
            if (!std::isfinite(candidate.position[axis]) || !std::isfinite(candidate.scale[axis]) ||
                candidate.scale[axis] < 1e-6f)
                return false;
            axes[axis] = glm::vec4{glm::vec3{matrix[axis]} / candidate.scale[axis], 0.0f};
        }
        if (glm::determinant(axes) < 0.0f)
        {
            candidate.scale.x = -candidate.scale.x;
            axes[0] = -axes[0];
        }
        glm::extractEulerAngleXYZ(axes, candidate.rotationRadians.x,
            candidate.rotationRadians.y, candidate.rotationRadians.z);
        const auto rebuilt = candidate.GizmoMatrix();
        for (int column = 0; column < 4; ++column)
        {
            const auto tolerance = column == 3 ? 1e-5f : 1e-5f * std::abs(candidate.scale[column]);
            for (int row = 0; row < 4; ++row)
                if (!std::isfinite(matrix[column][row]) || !std::isfinite(rebuilt[column][row]) ||
                    std::abs(matrix[column][row] - rebuilt[column][row]) > tolerance)
                    return false;
        }
        *this = candidate;
        return true;
    }

    bool Transform::TrySetPivot(const glm::vec3& value) noexcept
    {
        for (int axis = 0; axis < 3; ++axis)
            if (!std::isfinite(value[axis])) return false;

        // Move the transform origin to the new pivot without moving geometry.
        const glm::vec3 newPosition{ModelMatrix() * glm::vec4{value, 1.0f}};
        for (int axis = 0; axis < 3; ++axis)
            if (!std::isfinite(newPosition[axis])) return false;
        position = newPosition;
        pivot = value;
        return true;
    }
}
