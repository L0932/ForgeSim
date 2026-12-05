#include "LightGizmoTransform.hpp"
#include "SceneTransformEditor.hpp"
#include "GizmoTransform.hpp"
#include "NodeGizmoTransform.hpp"
#include "ModelNodeQuery.hpp"
#include "ObjectTransformSelection.hpp"

#include <type_traits>
#include <utility>

namespace ForgeSim::Sandbox
{
	namespace
	{
        bool SameNodeAdjustment(const Transform& a, const Transform& b)
        {
            return a.position==b.position && a.rotationRadians==b.rotationRadians &&
                a.scale==b.scale && a.pivot==b.pivot;
        }
		[[nodiscard]] Transform ReadTransform(
			const SandboxObject& object)
		{
			return object.transform;
		}

		[[nodiscard]] Transform ReadTransform(
			const PointLight& light)
		{
			Transform transform;
			transform.position = light.position;
			return transform;
		}

		[[nodiscard]] bool SupportsOperation(
			const SandboxObject&,
			GizmoOperation operation)
		{
			return operation == GizmoOperation::Translate ||
				operation == GizmoOperation::Rotate ||
				operation == GizmoOperation::Scale;
		}

		[[nodiscard]] bool SupportsOperation(
			const DirectionalLight&,
			GizmoOperation operation)
		{
			return operation == GizmoOperation::Translate ||
				operation == GizmoOperation::Rotate;
		}

		[[nodiscard]] bool SupportsOperation(
			const PointLight&,
			GizmoOperation operation)
		{
			return operation == GizmoOperation::Translate;
		}

		[[nodiscard]] bool SupportsOperation(
			const SpotLight&,
			GizmoOperation operation)
		{
			return operation == GizmoOperation::Translate ||
				operation == GizmoOperation::Rotate;
		}

		template<typename Target>
		[[nodiscard]] bool TryReadTransform(
			const Target& target,
			Transform& transform)
		{
			transform = ReadTransform(target);
			return true;
		}

		[[nodiscard]] bool TryReadTransform(
			const DirectionalLight& light,
			Transform& transform)
		{
			return TryCreateLightGizmoTransform(
				light.position,
				-light.directionToLight,
				transform);
		}

		[[nodiscard]] bool TryReadTransform(
			const SpotLight& light,
			Transform& transform)
		{
			return TryCreateLightGizmoTransform(
				light.position,
				light.emissionDirection,
				transform);
		}

		void WriteTransform(
			SandboxObject& object,
			const Transform& transform,
			GizmoOperation)
		{
			object.transform = transform;
		}

		void WriteTransform(
			DirectionalLight& light,
			const Transform& transform,
			GizmoOperation operation)
		{
			if (operation == GizmoOperation::Translate)
			{
				light.position = transform.position;
			}
			else if (operation == GizmoOperation::Rotate)
			{
				light.directionToLight =
					-LightGizmoEmissionDirection(transform);
			}
		}

		void WriteTransform(
			PointLight& light,
			const Transform& transform,
			GizmoOperation)
		{
			light.position = transform.position;
		}

		void WriteTransform(
			SpotLight& light,
			const Transform& transform,
			GizmoOperation operation)
		{
			if (operation == GizmoOperation::Translate)
			{
				light.position = transform.position;
			}
			else if (operation == GizmoOperation::Rotate)
			{
				light.emissionDirection =
					LightGizmoEmissionDirection(transform);
			}
		}

		[[nodiscard]] SceneTransformEdit MakeEdit(
			const SandboxObject& object,
			const Transform& before,
			const Transform& after,
			GizmoOperation)
		{
			return ObjectTransformEdit{
				.objectId = object.id,
				.before = before,
				.after = after
			};
		}

		[[nodiscard]] SceneTransformEdit MakeEdit(
			const DirectionalLight& light,
			const Transform& before,
			const Transform& after,
			GizmoOperation operation)
		{
			if (operation == GizmoOperation::Translate)
			{
				return DirectionalLightPositionEdit{
					.lightId = light.id,
					.before = before.position,
					.after = after.position
				};
			}

			return DirectionalLightDirectionEdit{
				.lightId = light.id,
				.before = light.directionToLight,
				.after = -LightGizmoEmissionDirection(after)
			};
		}

		[[nodiscard]] SceneTransformEdit MakeEdit(
			const PointLight& light,
			const Transform& before,
			const Transform& after,
			GizmoOperation)
		{
			return PointLightPositionEdit{
				.lightId = light.id,
				.before = before.position,
				.after = after.position
			};
		}

		[[nodiscard]] SceneTransformEdit MakeEdit(
			const SpotLight& light,
			const Transform& before,
			const Transform& after,
			GizmoOperation operation)
		{
			return SpotLightPoseEdit{
				.lightId = light.id,
				.before = {
					.position = before.position,
					.emissionDirection =
						light.emissionDirection
				},
				.after = {
					.position =
						operation == GizmoOperation::Translate
						? after.position
						: before.position,
					.emissionDirection =
						operation == GizmoOperation::Rotate
						? LightGizmoEmissionDirection(after)
						: light.emissionDirection
				}
			};
		}
	}

    bool SceneTransformEditor::SetObjectPivot(SandboxObject& object, const glm::vec3& pivot)
    {
        if (IsActive() || m_PendingEdit || m_PendingObjectEdits || m_PendingNodeEdit || object.transform.pivot == pivot)
            return false;
        Transform after = object.transform;
        if (!after.TrySetPivot(pivot)) return false;
        m_History.RecordApplied(ObjectTransformEdit{
            .objectId = object.id, .before = object.transform, .after = after});
        object.transform = after;
        return true;
    }

    bool SceneTransformEditor::ExtractNode(SandboxScene& scene, SceneSelection& selection,
        const ModelNodeSelection& target, const ModelNodeQuery& query, const std::string& name)
    {
        if (m_WasActive || IsActive() || m_PendingEdit || m_PendingObjectEdits || m_PendingNodeEdit) return false;
        const auto* source = scene.FindObject(target.objectId);
        if (!source || source->modelPath != target.modelReference || !source->detachedModel ||
            !source->sourceRevision || source->unresolvedSourceOverrides) return false;

        auto extracted = *source;
        if (!query.IsolateSubtree(target.nodeIndex, extracted.nodeOverrides)) return false;
        extracted.localBounds = query.ModelBounds(extracted.nodeOverrides);
        if (!extracted.localBounds) return false;

        SandboxScene prepared = scene;
        extracted.name = name;
        extracted.id = prepared.AddModelObject(extracted.name, extracted.modelPath);
        ObjectBatchEdit batch;
        batch.beforeSelection = selection;
        batch.afterSelection.emplace().SelectObject(extracted.id);
        batch.edits.emplace_back(ObjectCreationEdit{std::move(extracted), scene.Objects().size(),
            scene.IsObjectVisible(source->id)});
        return m_History.ApplyObjectBatch(scene, std::move(batch), &selection);
    }

    bool SceneTransformEditor::SetNodeSuppressed(SandboxScene& scene, SceneSelection& selection,
        const ModelNodeSelection& target, bool suppressed)
    {
        if (m_WasActive || IsActive() || m_PendingEdit || m_PendingObjectEdits || m_PendingNodeEdit) return false;
        const auto* object = scene.FindObject(target.objectId);
        if (!object || object->modelPath != target.modelReference || !object->sourceRevision ||
            object->unresolvedSourceOverrides) return false;
        auto updated = *object;
        const bool changed = suppressed ? updated.nodeOverrides.Suppress(target.nodeIndex)
            : updated.nodeOverrides.Restore(target.nodeIndex);
        if (!changed) return false;

        const auto index = static_cast<std::size_t>(object - scene.Objects().data());
        const bool visible = scene.IsObjectVisible(object->id);
        ObjectBatchEdit batch;
        batch.beforeSelection = selection;
        if (suppressed) batch.afterSelection.emplace().SelectObject(object->id);
        else batch.afterSelection = selection;
        batch.edits.emplace_back(ObjectRemovalEdit{*object, index, visible});
        batch.edits.emplace_back(ObjectCreationEdit{std::move(updated), index, visible});
        return m_History.ApplyObjectBatch(scene, std::move(batch), &selection);
    }

    void SceneTransformEditor::RecordObjectEdits(ObjectBatchEdit batch)
    {
        if (!batch.edits.empty()) m_History.RecordApplied(std::move(batch));
    }

    bool SceneTransformEditor::SetSelectedObjectPivots(SandboxScene& scene, const SceneSelection& selection,
        const Renderer::AxisAlignedBoundingBox& fallbackBounds, bool boundsCenter)
    {
        if (IsActive() || m_PendingEdit || m_PendingObjectEdits || m_PendingNodeEdit) return false;
        ObjectBatchEdit batch;
        for (const auto id : selection.SelectedObjectIds())
        {
            const auto* object = scene.FindObject(id);
            if (!object) return false;
            const auto bounds = object->localBounds.value_or(fallbackBounds);
            auto after = object->transform;
            const auto pivot = boundsCenter ? bounds.minimum * 0.5f + bounds.maximum * 0.5f : glm::vec3{0.0f};
            if (after.pivot == pivot) continue;
            if (!after.TrySetPivot(pivot)) return false;
            batch.edits.emplace_back(ObjectTransformEdit{id, object->transform, after});
        }
        return m_History.ApplyObjectBatch(scene, std::move(batch));
    }

    bool SceneTransformEditor::SetSelectionVisible(SandboxScene& scene, const SceneSelection& selection, bool visible)
    {
        if (IsActive() || m_PendingEdit || m_PendingObjectEdits || m_PendingNodeEdit) return false;
        ObjectBatchEdit batch;
        for (const auto id : selection.SelectedObjectIds())
            if (scene.FindObject(id) && scene.IsObjectVisible(id) != visible)
                batch.edits.emplace_back(ObjectVisibilityEdit{id, scene.IsObjectVisible(id), visible});
        return m_History.ApplyObjectBatch(scene, std::move(batch));
    }

    void SceneTransformEditor::EditObjectGroup(const SceneTransformEditorContext& context)
    {
        const auto& targets = m_PendingObjectEdits ? m_DragSelection : context.selection;
        const auto active = targets.SelectedObjectId();
        auto* object = active ? context.scene.FindObject(*active) : nullptr;
        if (!object) return;
        auto groupContext = context;
        if (m_PendingObjectEdits) groupContext.operation = m_GroupDragOperation;
        const auto operation = groupContext.operation;
        const bool moving = operation == GizmoOperation::Translate;
        if (!moving && !CanTransformObjectSelection(context.scene, targets)) return;
        const auto before = object->transform;
        auto matrix = before.GizmoMatrix();
        if (moving)
        {
            glm::dvec3 sum{0.0};
            for (const auto id : targets.SelectedObjectIds())
            {
                const auto* member = context.scene.FindObject(id);
                if (!member) return;
                sum += glm::dvec3{member->parentWorld * glm::vec4{member->transform.position, 1.0f}};
            }
            matrix = glm::mat4{1.0f};
            matrix[3] = glm::vec4{glm::vec3{sum / static_cast<double>(targets.SelectedObjectIds().size())}, 1.0f};
            groupContext.space = GizmoSpace::World;
        }
        const auto initial = matrix;
        m_Interaction = DrawGizmo(matrix, groupContext, true);
        if (!m_Interaction.changed) return;
        auto after = before;
        std::optional<ObjectBatchEdit> latest;
        if (moving)
            latest = BuildObjectGroupMove(context.scene, targets, glm::vec3{matrix[3] - initial[3]});
        else if (TryApplyGizmoTransform(after, matrix, operation))
            latest = BuildObjectTransformEdits(context.scene, targets, before, after, operation);
        if (!latest) return;
        if (!m_PendingObjectEdits)
        {
            m_GroupDragOperation = operation;
            m_DragSelection = targets;
            m_PendingObjectEdits = *latest;
        }
        else
        {
            for (std::size_t i = 0; i < latest->edits.size(); ++i)
                std::get<ObjectTransformEdit>(m_PendingObjectEdits->edits[i]).after =
                    std::get<ObjectTransformEdit>(latest->edits[i]).after;
        }
        for (const auto& edit : latest->edits)
        {
            const auto& item = std::get<ObjectTransformEdit>(edit);
            context.scene.FindObject(item.objectId)->transform = item.after;
        }
    }

    bool SceneTransformEditor::RevertModelOverrides(SandboxObject& object, std::uint64_t currentRevision,
        std::optional<std::uint64_t> bindingRevision)
    {
        if (IsActive() || m_PendingEdit || m_PendingObjectEdits || m_PendingNodeEdit) return false;
        if (!object.unresolvedSourceOverrides && object.nodeOverrides.empty() && object.displacement.empty())
            return false;

        m_History.RecordApplied(RevertModelOverridesEdit{
            object.id, object.modelPath,
            object.unresolvedSourceOverrides ? *object.unresolvedSourceOverrides :
                UnresolvedSourceOverrides{object.nodeOverrides, object.displacement},
            object.sourceRevision, currentRevision, object.unresolvedSourceOverrides.has_value(),
            object.sourceBindingRevision, bindingRevision});
        object.nodeOverrides.clear();
        object.displacement.clear();
        object.unresolvedSourceOverrides.reset();
        object.sourceRevision = currentRevision;
        object.sourceBindingRevision = bindingRevision;
        return true;
    }

    bool SceneTransformEditor::SetDisplacement(SandboxObject& object, const MaterialDisplacements& value)
    {
        if (IsActive() || m_PendingEdit || m_PendingObjectEdits || m_PendingNodeEdit) return false;
        if (object.unresolvedSourceOverrides) return false;
        for (const auto& [material, height] : value)
        { static_cast<void>(material); ValidateMaterialDisplacement(height); }
        if (object.displacement == value) return false;
        auto before = object.displacement;
        auto after = value;
        m_History.RecordApplied(MaterialDisplacementEdit{object.id,object.modelPath,before,after});
        object.displacement.swap(after);
        return true;
    }

    bool SceneTransformEditor::SetNodeOverride(SandboxObject& object, std::size_t nodeIndex,
        const std::optional<Transform>& requested)
    {
        if (requested && !ValidNodeOverride(*requested)) return false;
        const auto value = requested && IsIdentityNodeAdjustment(*requested) ? std::nullopt : requested;
        if (IsActive() || m_PendingEdit || m_PendingObjectEdits || m_PendingNodeEdit) return false;
        if (object.unresolvedSourceOverrides) return false;
        const auto found = object.nodeOverrides.find(nodeIndex);
        const std::optional<Transform> before = found == object.nodeOverrides.end() ? std::nullopt : std::optional{found->second};
        if (!before && !value) return false;
        if (before && value && before->position==value->position && before->rotationRadians==value->rotationRadians &&
            before->scale==value->scale && before->pivot==value->pivot) return false;
        if (value) object.nodeOverrides.insert_or_assign(nodeIndex,*value);
        else object.nodeOverrides.erase(nodeIndex);
        m_History.RecordApplied(NodeTransformOverrideEdit{object.id,object.modelPath,nodeIndex,before,value});
        return true;
    }

    void SceneTransformEditor::EditNode(const SceneTransformEditorContext& context)
    {
        const ModelNodeSelection target = m_PendingNodeEdit
            ? ModelNodeSelection{m_PendingNodeEdit->objectId,m_PendingNodeEdit->nodeIndex,m_PendingNodeEdit->modelPath}
            : *context.selection.SelectedNode();
        auto* owner = context.scene.FindObject(target.objectId);
        if (!owner || owner->modelPath != target.modelReference || owner->unresolvedSourceOverrides)
        { m_PendingNodeEdit.reset(); return; }
        if (!context.scene.IsObjectVisible(owner->id) || (!context.inspectNodes && !context.inspectObjectNodes)) return;
        const auto* query = context.inspectObjectNodes ? context.inspectObjectNodes(*owner) : context.inspectNodes(target.modelReference);
        if (!query || !query->Find(target.nodeIndex)) return;
        try
        {
            const auto base = NodeGizmoBase(*query,target.nodeIndex,owner->WorldMatrix(),owner->nodeOverrides);
            if (!base) { m_NodeGizmoMessage="Node gizmo unavailable: the parent transform is singular or invalid."; return; }
            const auto found = owner->nodeOverrides.find(target.nodeIndex);
            const std::optional<Transform> original = found==owner->nodeOverrides.end()
                ? std::nullopt : std::optional{found->second};
            const auto before = original.value_or(Transform{});
            auto after = before;
            auto matrix = *base * before.GizmoMatrix();
            const auto initialMatrix=matrix;
            auto dragContext = context;
            if (m_PendingNodeEdit)
            { dragContext.operation=m_NodeDragOperation; dragContext.space=m_NodeDragSpace; }
            m_Interaction=DrawGizmo(matrix,dragContext,true);
            if (!m_Interaction.changed || matrix==initialMatrix) return;
            const auto dragStart=m_PendingNodeEdit ? m_PendingNodeEdit->before.value_or(Transform{}) : before;
            if (m_PendingNodeEdit && matrix==*base*dragStart.GizmoMatrix()) after=dragStart;
            else if (!TryApplyNodeGizmoTransform(after,*base,matrix,dragContext.operation))
            { m_NodeGizmoMessage="This drag would add shear to the node adjustment. Try local axes or the Inspector."; return; }
            if (SameNodeAdjustment(after,before)) return;
            auto candidate=owner->nodeOverrides;
            const auto adjusted = IsIdentityNodeAdjustment(after) ? std::nullopt : std::optional{after};
            if (adjusted) candidate.insert_or_assign(target.nodeIndex, *adjusted);
            else candidate.erase(target.nodeIndex);
            const auto localBounds=query->ModelBounds(candidate);
            static_cast<void>(query->WorldBounds(target.nodeIndex,owner->WorldMatrix(),candidate));
            if (!m_PendingNodeEdit)
            {
                m_PendingNodeEdit=NodeTransformOverrideEdit{owner->id,owner->modelPath,target.nodeIndex,original,adjusted};
                m_NodeDragOperation=dragContext.operation; m_NodeDragSpace=dragContext.space;
            }
            else m_PendingNodeEdit->after=adjusted;
            owner->nodeOverrides=std::move(candidate);
            owner->localBounds=localBounds;
        }
        catch(const std::invalid_argument&)
        { m_NodeGizmoMessage="Node gizmo edit rejected: the resulting hierarchy or bounds are invalid."; }
    }

	void SceneTransformEditor::BeginFrame()
	{
		m_Gizmo.BeginFrame();
	}

	template<typename Target>
	void SceneTransformEditor::EditTarget(
		Target& target,
		const SceneTransformEditorContext& context)
	{
		Transform before;

		if (!TryReadTransform(target, before))
		{
			return;
		}

		Transform after = before;
        glm::mat4 parentWorld{1.0f};
        if constexpr (std::is_same_v<Target, SandboxObject>) parentWorld = target.parentWorld;
		glm::mat4 matrix = parentWorld * before.GizmoMatrix();

		const bool operationSupported =
			SupportsOperation(target, context.operation);

		m_Interaction = DrawGizmo(
			matrix,
			context,
			operationSupported);

		if (!operationSupported ||
			!m_Interaction.changed ||
			!TryApplyGizmoTransform(
				after,
				glm::inverse(parentWorld) * matrix,
				context.operation))
		{
			return;
		}

		SceneTransformEdit edit = MakeEdit(
			target,
			before,
			after,
			context.operation);

		if (!m_PendingEdit)
		{
			m_PendingEdit = std::move(edit);
		}
		else
		{
			// Preserve the original state from the start
			// of the drag and update only its final state.
			std::visit(
				[this](const auto& latest)
				{
					using Edit =
						std::decay_t<decltype(latest)>;

					std::get<Edit>(*m_PendingEdit).after =
						latest.after;
				},
				edit);
		}

		WriteTransform(target, after, context.operation);
	}

	GizmoInteraction SceneTransformEditor::DrawGizmo(
		glm::mat4& matrix,
		const SceneTransformEditorContext& context,
		bool operationSupported)
	{
		return m_Gizmo.Draw(
			ViewportTransformGizmoContext{
				.view = context.view,
				.projection = context.projection,
				.transform = matrix,
				.viewportPosition = context.viewportPosition,
				.viewportSize = context.viewportSize,
				.operation = context.operation,
				.space = context.space,
				.enabled =
					operationSupported &&
					!context.navigationActive &&
					(m_WasActive || context.viewportHovered)
			});
	}

	void SceneTransformEditor::Update(
		const SceneTransformEditorContext& context)
	{
		m_WasActive = m_Interaction.active;
		m_Interaction = {};

        m_NodeGizmoMessage={};
        if (m_PendingNodeEdit || (!m_PendingEdit && !m_PendingObjectEdits && context.selection.SelectedNode()))
        {
            EditNode(context);
        }
        else if (m_PendingObjectEdits || (!m_PendingEdit && context.selection.SelectedObjectIds().size() > 1))
        {
            EditObjectGroup(context);
        }
        else if (m_PendingEdit)
		{
			// Continue editing the original target even
			// if selection changes through another UI.
			std::visit(
				[this, &context](const auto& edit)
				{
					using Edit =
						std::decay_t<decltype(edit)>;

					if constexpr (
						std::is_same_v<
						Edit,
						ObjectTransformEdit>)
					{
						if (SandboxObject* object =
							context.scene.FindObject(
								edit.objectId))
						{
							EditTarget(*object, context);
						}
					}
					else if constexpr (
						std::is_same_v<
						Edit,
						PointLightPositionEdit>)
					{
						if (context.showLights &&
							context.operation ==
							GizmoOperation::Translate)
						{
							for (PointLight& light :
								context.scene.PointLights())
							{
								if (light.id == edit.lightId)
								{
									EditTarget(light, context);
									break;
								}
							}
						}
					}
					else if constexpr (
						std::is_same_v<
						Edit,
						SpotLightPoseEdit>)
					{
						if (context.showLights &&
							(context.operation ==
								GizmoOperation::Translate ||
								context.operation ==
								GizmoOperation::Rotate))
						{
							for (SpotLight& light :
								context.scene.SpotLights())
							{
								if (light.id == edit.lightId)
								{
									EditTarget(light, context);
									break;
								}
							}
						}
					}
					else if constexpr (
						std::is_same_v<Edit, DirectionalLightDirectionEdit> ||
						std::is_same_v<Edit, DirectionalLightPositionEdit>)
					{
						if (context.showLights &&
							(context.operation == GizmoOperation::Translate ||
								context.operation == GizmoOperation::Rotate))
						{
							DirectionalLight& light =
								context.scene.MainDirectionalLight();

							if (light.id == edit.lightId)
							{
								EditTarget(light, context);
							}
						}
					}
				},
				*m_PendingEdit);
		}
		else if (const auto objectId =
			context.selection.SelectedObjectId())
		{
			if (SandboxObject* object =
				context.scene.FindObject(*objectId))
			{
				EditTarget(*object, context);
			}
		}
		else if (const auto lightId =
			context.selection.SelectedLightId();
			lightId && context.showLights)
		{
			DirectionalLight& directional =
				context.scene.MainDirectionalLight();

			if (directional.id == *lightId)
			{
				EditTarget(directional, context);
			}
			else
			{
				bool found = false;

				for (PointLight& light : context.scene.PointLights())
				{
					if (light.id == *lightId)
					{
						EditTarget(light, context);
						found = true;
						break;
					}
				}

				if (!found)
				{
					for (SpotLight& light : context.scene.SpotLights())
					{
						if (light.id == *lightId)
						{
							EditTarget(light, context);
							break;
						}
					}
				}
			}
		}

		if (!m_Interaction.active)
		{
			FinishEdit();
		}
	}

	void SceneTransformEditor::FinishEdit()
	{
        if (m_PendingNodeEdit)
        {
            const auto& before=m_PendingNodeEdit->before;
            const auto& after=m_PendingNodeEdit->after;
            if (before.has_value()!=after.has_value() ||
                (before && after && !SameNodeAdjustment(*before,*after)))
                m_History.RecordApplied(std::move(*m_PendingNodeEdit));
            m_PendingNodeEdit.reset();
        }
        if (m_PendingObjectEdits)
        {
            RecordObjectEdits(std::move(*m_PendingObjectEdits));
            m_PendingObjectEdits.reset();
            m_DragSelection.Clear();
        }
		if (m_PendingEdit)
		{
            std::visit([this](auto& edit) { m_History.RecordApplied(std::move(edit)); }, *m_PendingEdit);

			m_PendingEdit.reset();
		}
	}

	bool SceneTransformEditor::IsActive() const noexcept
	{
		return m_Interaction.active;
	}

	bool SceneTransformEditor::SuppressesPicking() const noexcept
	{
		return m_WasActive ||
			m_Interaction.hovered ||
			m_Interaction.active;
	}

    bool SceneTransformEditor::CanUndo() const noexcept
    {
        return !m_WasActive && !IsActive() && !m_PendingEdit && !m_PendingObjectEdits && !m_PendingNodeEdit && m_History.CanUndo();
    }

    bool SceneTransformEditor::CanRedo() const noexcept
    {
        return !m_WasActive && !IsActive() && !m_PendingEdit && !m_PendingObjectEdits && !m_PendingNodeEdit && m_History.CanRedo();
    }

	bool SceneTransformEditor::Undo(SandboxScene& scene, SceneSelection* selection)
	{
		if (m_WasActive || IsActive())
		{
			return false;
		}

		return m_History.Undo(scene, selection);
	}

	bool SceneTransformEditor::Redo(SandboxScene& scene, SceneSelection* selection)
	{
		if (m_WasActive || IsActive())
		{
			return false;
		}

		return m_History.Redo(scene, selection);
	}

    bool SceneTransformEditor::DuplicateSelection(SandboxScene& scene, SceneSelection& selection)
    {
        if (m_WasActive || IsActive() || m_PendingEdit || m_PendingObjectEdits || m_PendingNodeEdit) return false;
        return m_History.DuplicateSelection(scene, selection);
    }

    std::string SceneTransformEditor::ReparentObjects(SandboxScene& scene, std::span<const SandboxObjectId> ids,
        std::optional<SandboxObjectId> parentId)
    {
        if (IsActive() || m_PendingEdit || m_PendingObjectEdits || m_PendingNodeEdit)
            return "Finish the current edit before changing the parent.";
        return m_History.ReparentObjects(scene, ids, parentId);
    }

    bool SceneTransformEditor::RenameObject(SandboxScene& scene, SandboxObjectId id, std::string name)
    {
        if (IsActive() || m_PendingEdit || m_PendingObjectEdits || m_PendingNodeEdit) return false;
        return m_History.RenameObject(scene, id, std::move(name));
    }

    bool SceneTransformEditor::CreateEmptyGroup(SandboxScene& scene, SceneSelection& selection, const glm::vec3& position,
        std::optional<SandboxObjectId> parentId)
    {
        if (m_WasActive || IsActive() || m_PendingEdit || m_PendingObjectEdits || m_PendingNodeEdit) return false;
        return m_History.CreateEmptyGroup(scene, selection, position, parentId);
    }

    bool SceneTransformEditor::CreateCube(SandboxScene& scene, SceneSelection& selection, const glm::vec3& position)
    {
        if (m_WasActive || IsActive() || m_PendingEdit || m_PendingObjectEdits || m_PendingNodeEdit) return false;
        return m_History.CreateCube(scene, selection, position);
    }

    bool SceneTransformEditor::CreateLight(SandboxScene& scene, SceneSelection& selection,
        SceneLightKind type, const glm::vec3& position, const glm::vec3& direction, float range)
    {
        if (m_WasActive || IsActive() || m_PendingEdit || m_PendingObjectEdits || m_PendingNodeEdit) return false;
        return m_History.CreateLight(scene, selection, type, position, direction, range);
    }

    bool SceneTransformEditor::DeleteSelection(SandboxScene& scene, SceneSelection& selection)
    {
        if (m_WasActive || IsActive() || m_PendingEdit || m_PendingObjectEdits || m_PendingNodeEdit) return false;
        return m_History.DeleteSelection(scene, selection);
    }

	void SceneTransformEditor::ClearHistory()
	{
        m_PendingNodeEdit.reset();
        m_NodeGizmoMessage={};
		m_PendingEdit.reset();
        m_PendingObjectEdits.reset();
        m_DragSelection.Clear();
		m_History.Clear();
	}
}