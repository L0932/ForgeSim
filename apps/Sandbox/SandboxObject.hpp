#pragma once
#include "MaterialDisplacement.hpp"

#include "Transform.hpp"
#include "NodeTransformOverrides.hpp"
#include <ForgeSim/Renderer/Bounds.hpp>
#include <optional>

#include <cstdint>
#include <string>

namespace ForgeSim::Sandbox
{
	using SandboxObjectId = std::uint64_t;

    struct UnresolvedSourceOverrides
    {
        NodeTransformOverrides nodes;
        MaterialDisplacements displacement;
    };

	struct SandboxObject
	{
		SandboxObjectId id;
		Transform transform;

		std::string name = "Object";

		// Project-relative UTF-8 model reference.
		std::string modelPath;
        // Runtime model bounds; reconstructed when loading resources.
        std::optional<Renderer::AxisAlignedBoundingBox> localBounds = std::nullopt;
        NodeTransformOverrides nodeOverrides{};
        MaterialDisplacements displacement{};
        std::optional<std::uint64_t> sourceRevision = std::nullopt;
        bool detachedModel = false;
        std::optional<std::uint64_t> sourceBindingRevision = std::nullopt;
        // Kept for save/reopen, never passed to geometry or node evaluation.
        std::optional<UnresolvedSourceOverrides> unresolvedSourceOverrides = std::nullopt;
        std::optional<SandboxObjectId> parentId = std::nullopt;
        glm::mat4 parentWorld{1.0f};
        [[nodiscard]] glm::mat4 WorldMatrix() const noexcept { return parentWorld * transform.ModelMatrix(); }
	};
}