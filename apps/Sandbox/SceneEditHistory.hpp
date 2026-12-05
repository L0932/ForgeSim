#pragma once

#include "SandboxScene.hpp"
#include "SceneSelection.hpp"
#include "Transform.hpp"

#include <cstddef>
#include <variant>
#include <vector>

namespace ForgeSim::Sandbox
{
	struct ObjectTransformEdit
	{
		SandboxObjectId objectId;
		Transform before;
		Transform after;
	};

    struct ObjectParentEdit
    {
        SandboxObjectId objectId;
        std::optional<SandboxObjectId> beforeParent, afterParent;
        Transform before, after;
    };

    struct ObjectNameEdit
    {
        SandboxObjectId objectId;
        std::string before, after;
    };

    struct MaterialDisplacementEdit
    {
        SandboxObjectId objectId;
        std::string modelPath;
        MaterialDisplacements before, after;
    };

    struct NodeTransformOverrideEdit
    {
        SandboxObjectId objectId;
        std::string modelPath;
        std::size_t nodeIndex;
        std::optional<Transform> before;
        std::optional<Transform> after;
    };

    struct RevertModelOverridesEdit
    {
        SandboxObjectId objectId;
        std::string modelPath;
        UnresolvedSourceOverrides before;
        std::optional<std::uint64_t> beforeRevision;
        std::uint64_t currentRevision;
        bool wasUnresolved;
        std::optional<std::uint64_t> beforeBindingRevision;
        std::optional<std::uint64_t> currentBindingRevision;
    };

	struct PointLightPositionEdit
	{
		SceneLightId lightId;
		glm::vec3 before;
		glm::vec3 after;
	};

	struct SpotLightPose
	{
		glm::vec3 position;
		glm::vec3 emissionDirection;
	};

	struct SpotLightPoseEdit
	{
		SceneLightId lightId;
		SpotLightPose before;
		SpotLightPose after;
	};

	struct DirectionalLightDirectionEdit
	{
		SceneLightId lightId;
		glm::vec3 before;
		glm::vec3 after;
	};

	struct DirectionalLightPositionEdit
	{
		SceneLightId lightId;
		glm::vec3 before;
		glm::vec3 after;
	};

    struct ObjectCreationEdit { SandboxObject object; std::size_t index; bool visible; };
    struct ObjectRemovalEdit { SandboxObject object; std::size_t index; bool visible; };
    struct PointLightRemovalEdit { PointLight light; std::size_t index; bool visible; };
    struct SpotLightRemovalEdit { SpotLight light; std::size_t index; bool visible; };
    struct DirectionalLightRemovalEdit { DirectionalLight light; bool visible; };
    struct DirectionalLightCreationEdit { DirectionalLight light; bool visible; };
    struct PointLightCreationEdit { PointLight light; std::size_t index; bool visible; };
    struct SpotLightCreationEdit { SpotLight light; std::size_t index; bool visible; };

    struct ObjectVisibilityEdit { SandboxObjectId objectId; bool before; bool after; };
    using ObjectEdit = std::variant<ObjectTransformEdit, ObjectParentEdit, ObjectCreationEdit, ObjectRemovalEdit, ObjectVisibilityEdit>;
    struct ObjectBatchEdit
    {
        std::vector<ObjectEdit> edits;
        std::optional<SceneSelection> beforeSelection;
        std::optional<SceneSelection> afterSelection;
    };

    [[nodiscard]] bool SelectionIncludesSceneParent(const SandboxScene& scene, const SceneSelection& selection);
    [[nodiscard]] bool CanDuplicateSceneSelection(const SandboxScene& scene, const SceneSelection& selection);
    [[nodiscard]] bool CanDeleteSceneSelection(const SandboxScene& scene, const SceneSelection& selection);

    using SceneTransformEdit = std::variant<ObjectTransformEdit, PointLightPositionEdit,
        SpotLightPoseEdit, DirectionalLightDirectionEdit, DirectionalLightPositionEdit>;

	using SceneEdit = std::variant<ObjectNameEdit, MaterialDisplacementEdit, NodeTransformOverrideEdit, RevertModelOverridesEdit,
		ObjectTransformEdit,
		PointLightPositionEdit,
		SpotLightPoseEdit,
		DirectionalLightDirectionEdit,
		DirectionalLightPositionEdit, ObjectRemovalEdit, PointLightRemovalEdit,
        SpotLightRemovalEdit, DirectionalLightRemovalEdit, DirectionalLightCreationEdit,
        PointLightCreationEdit, SpotLightCreationEdit, ObjectCreationEdit, ObjectBatchEdit>;

	class SceneEditHistory final
	{
	public:
		// The caller has already applied the edit to the scene.
		// Recording a new edit discards the redo branch.
		void RecordApplied(SceneEdit edit);
        [[nodiscard]] bool ApplyObjectBatch(SandboxScene& scene, ObjectBatchEdit batch, SceneSelection* selection = nullptr);

		[[nodiscard]] bool Undo(SandboxScene& scene, SceneSelection* selection = nullptr);
		[[nodiscard]] bool Redo(SandboxScene& scene, SceneSelection* selection = nullptr);

		[[nodiscard]] bool CanUndo() const noexcept;
		[[nodiscard]] bool CanRedo() const noexcept;

        [[nodiscard]] bool DuplicateSelection(SandboxScene& scene, SceneSelection& selection);
        [[nodiscard]] std::string ReparentObjects(SandboxScene& scene, std::span<const SandboxObjectId> ids,
            std::optional<SandboxObjectId> parentId);
        [[nodiscard]] std::string ReparentObject(SandboxScene& scene, SandboxObjectId id,
            std::optional<SandboxObjectId> parentId);
        [[nodiscard]] bool RenameObject(SandboxScene& scene, SandboxObjectId id, std::string name);
        [[nodiscard]] bool CreateEmptyGroup(SandboxScene& scene, SceneSelection& selection, const glm::vec3& position,
            std::optional<SandboxObjectId> parentId = std::nullopt);
        [[nodiscard]] bool CreateCube(SandboxScene& scene, SceneSelection& selection, const glm::vec3& position);
        [[nodiscard]] bool CreateLight(SandboxScene& scene, SceneSelection& selection,
            SceneLightKind type, const glm::vec3& position, const glm::vec3& direction, float range);
        [[nodiscard]] bool DeleteSelection(SandboxScene& scene, SceneSelection& selection);

		// Call when replacing the scene
		void Clear() noexcept;

	private:
        bool CreateBuiltinObject(SandboxScene& scene, SceneSelection& selection,
            const glm::vec3& position, std::string name, std::string_view reference, float extent, std::optional<SandboxObjectId> parentId = std::nullopt);
		std::vector<SceneEdit> m_Edits;

		// Entries before this index are applied.
		// Entries at or after it are available for redo.
		std::size_t m_Position = 0;
	};
}