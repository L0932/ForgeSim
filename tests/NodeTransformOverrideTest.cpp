#include "ModelSourceValidation.hpp"
#include "SceneHierarchyTransforms.hpp"
#include "ModelLinkStatus.hpp"
#include "SceneTransformEditor.hpp"
#include "SceneSerializer.hpp"
#include "SceneDocumentValidation.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <nlohmann/json.hpp>
#include <glm/trigonometric.hpp>

using namespace ForgeSim;
using namespace ForgeSim::Sandbox;
namespace ForgeSim::Sandbox
{
    void ViewportTransformGizmo::BeginFrame() {}
    GizmoInteraction ViewportTransformGizmo::Draw(const ViewportTransformGizmoContext&) { return {}; }
}
static_assert(std::is_nothrow_move_constructible_v<SandboxObject>);
static_assert(std::is_nothrow_move_assignable_v<SandboxObject>);
static_assert(std::is_nothrow_move_constructible_v<SceneEdit>);
namespace
{
    void Require(bool condition, const char* message) { if(!condition) throw std::runtime_error(message); }
    bool Near(glm::vec3 a,glm::vec3 b) { return glm::length(a-b)<.0001f; }
    Assets::SceneAsset Asset()
    {
        Assets::SceneAsset asset; asset.nodes.resize(4); asset.rootNodeIndices={0};
        asset.nodes[0].childIndices={1,2}; asset.nodes[0].localTransform.translation={10,0,0};
        asset.nodes[1].meshIndex=0;asset.nodes[2].meshIndex=0;
        asset.nodes[2].localTransform.translation={4,0,0};
        // Node 3 deliberately lies outside the active scene.
        asset.meshes.resize(1);Assets::MeshPrimitiveData primitive;
        primitive.geometry.vertices.resize(3);
        primitive.geometry.vertices[0].position={0,0,0};
        primitive.geometry.vertices[1].position={1,0,0};
        primitive.geometry.vertices[2].position={0,1,0};
        primitive.geometry.indices={0,1,2}; asset.meshes[0].primitives.push_back(primitive);
        return asset;
    }
    void StorageAndMoves()
    {
        NodeTransformOverrides overrides;
        Transform first; first.position={1,2,3};
        Transform second; second.position={4,5,6};
        overrides.emplace(9,first); overrides.emplace(2,second); overrides[5]={};
        Require(overrides.size()==3 && overrides.begin()->first==2,"Sparse storage iterates in canonical index order");
        Require(!overrides.emplace(9,second).second && Near(overrides.at(9).position,first.position),"Duplicate insertion preserves existing value");
        overrides.insert_or_assign(9,second);
        const auto copy=overrides;
        NodeTransformOverrides moved=std::move(overrides);
        NodeTransformOverrides assigned; assigned[123]={}; assigned=std::move(moved);
        Require(assigned.size()==3 && !assigned.contains(123) && Near(assigned.at(9).position,second.position),"Move construction and assignment retain values and replace old storage");
        assigned.at(2).position={99,99,99};
        Require(Near(copy.at(2).position,second.position),"Copies retain independent value ownership");
        Require(assigned.erase(5)==1 && assigned.erase(5)==0 && !assigned.contains(5),"Erase handles present and missing keys");
        assigned.clear();Require(assigned.empty(),"Clear removes all overrides");
    }
    void Geometry()
    {
        auto asset=Asset();ModelNodeQuery query(asset);NodeTransformOverrides overrides;
        Transform adjustment;adjustment.position={0,3,0};overrides[1]=adjustment;
        const auto moved=query.WorldBounds(1,glm::mat4{1},overrides);
        Require(moved && Near(moved->minimum,{10,3,0}),"Node offset affects its own geometry");
        const auto sibling=query.WorldBounds(2,glm::mat4{1},overrides);
        Require(sibling && Near(sibling->minimum,{14,0,0}),"Sibling remains unchanged");
        const auto whole=query.ModelBounds(overrides);
        Require(whole && Near(whole->maximum,{15,4,0}),"Whole-instance bounds include edited geometry");
        Require(query.Pick(asset,{{10.2f,3.2f,5},{0,0,-1}},glm::mat4{1},overrides)->nodeIndex==1,
            "Picking follows moved geometry");
        Require(!query.Pick(asset,{{10.2f,.2f,5},{0,0,-1}},glm::mat4{1},overrides),"Old position no longer picks");
        Require(Near(query.WorldBounds(1,glm::mat4{1})->minimum,{10,0,0}),"Shared asset and unedited instances remain unchanged");
        adjustment.position={0,0,2};adjustment.rotationRadians.z=glm::radians(90.f);adjustment.scale={2,2,2};overrides[0]=adjustment;
        const auto matrices=query.Evaluate(overrides);
        Require(Near(glm::vec3{matrices[1]*glm::vec4{0,0,0,1}},{4,0,2}),"Parent rotation and scale transform the descendant offset");
        Require(Near(glm::vec3{matrices[2]*glm::vec4{0,0,0,1}},{10,8,2}),"Parent adjustment reaches sibling descendants");
        const auto instanced=query.WorldBounds(1,glm::translate(glm::mat4{1},glm::vec3{100,0,0}),overrides);
        Require(instanced && instanced->minimum.x>100,"Owner instance transform composes with node edits");
        overrides[3]={};bool rejected=false;
        try {static_cast<void>(query.ModelBounds(overrides));}catch(const std::invalid_argument&){rejected=true;}
        Require(rejected,"Overrides on unreachable asset nodes fail validation");
        // Matrix-authored nodes keep their full matrix; no lossy decomposition.
        asset.nodes[0].localTransform.matrix=std::array<float,16>{1,0,0,0, .5f,1,0,0, 0,0,1,0, 10,0,0,1};
        ModelNodeQuery matrixQuery(asset);overrides.clear();Transform offset;offset.position={0,2,0};overrides[0]=offset;
        Require(Near(glm::vec3{matrixQuery.Evaluate(overrides)[0]*glm::vec4{0,0,0,1}},{11,2,0}),"Matrix-authored shear is preserved");
    }
    void SourceRevisionValidation()
    {
        auto asset = Asset();
        asset.sourceRevision = 9876543210123456789ull;
        asset.sourceBindingRevision = 8886543210123456789ull;
        const ModelNodeQuery nodes{asset};
        SandboxScene scene;
        auto& object = scene.Objects().front();
        object.modelPath = "assets/model.glb";
        Require(!ValidateSourceOverrides(object, asset, nodes) && object.sourceRevision == asset.sourceRevision,
            "An unedited import records its source revision");

        Transform adjustment;
        adjustment.position = {0, 3, 0};
        object.nodeOverrides[1] = adjustment;
        auto saved = DeserializeSceneDocument(SerializeSceneDocument(scene.ToDocument()));
        Require(saved.objects.front().sourceRevision == asset.sourceRevision, "Source revision round trips");
        Require(!ValidateSourceOverrides(object, asset, nodes) && object.nodeOverrides.contains(1),
            "Matching revision retains the override");

        Require(saved.objects.front().sourceBindingRevision == asset.sourceBindingRevision,
            "Scene saves the compatibility revision");
        auto reformatted = asset;
        ++*reformatted.sourceRevision;
        SandboxScene compatible(saved);
        auto& compatibleObject = compatible.Objects().front();
        Require(!ValidateSourceOverrides(compatibleObject, reformatted, nodes) &&
            compatibleObject.nodeOverrides.contains(1) && compatibleObject.sourceRevision == reformatted.sourceRevision,
            "A compatible source reload keeps overrides and advances the exact revision");

        auto replaced = asset;
        ++*replaced.sourceRevision;
        ++*replaced.sourceBindingRevision;
        std::swap(replaced.nodes[1], replaced.nodes[2]);
        const ModelNodeQuery reordered{replaced};
        Require(ValidateSourceOverrides(object, replaced, reordered) && object.nodeOverrides.empty(),
            "A reachable index from a different revision must not affect the replacement node");
        Require(scene.ToDocument().objects.front().sourceRevision == asset.sourceRevision &&
            scene.ToDocument().objects.front().nodeOverrides.contains(1),
            "Saving an unresolved instance preserves the original edit and revision");

        SandboxScene reopened(scene.ToDocument());
        auto& recovered = reopened.Objects().front();
        Require(!ValidateSourceOverrides(recovered, asset, nodes) && recovered.nodeOverrides.contains(1),
            "Restoring the original source recovers the edit on reopening");
        recovered.nodeOverrides[3] = adjustment;
        Require(ValidateSourceOverrides(recovered, asset, nodes), "Even a matching revision requires reachable targets");

        auto old = nlohmann::json::parse(SerializeSceneDocument(saved));
        old["version"] = 6;
        old["objects"][0].erase("sourceRevision");
        old["objects"][0].erase("sourceBindingRevision");
        SandboxScene legacy(DeserializeSceneDocument(old.dump()));
        auto& unverified = legacy.Objects().front();
        Require(ValidateSourceOverrides(unverified, asset, nodes) && unverified.nodeOverrides.empty() &&
            !legacy.ToDocument().objects.front().sourceRevision &&
            legacy.ToDocument().objects.front().nodeOverrides.contains(1),
            "Legacy edits remain recoverable without binding an unverified index");
    }

    void RevertSourceOverrides()
    {
        SandboxScene scene;
        auto& object = scene.Objects().front();
        object.modelPath = "models/helmet.glb";
        object.sourceRevision = 42;
        const auto id = object.id;
        SceneTransformEditor editor;
        Transform offset;
        offset.scale = {2, 2, 2};
        Require(editor.SetNodeOverride(object, 1, offset), "Apply a node override");
        Require(GetModelLinkStatus(object, true) == ModelLinkStatus::Overridden, "Edit marks the instance overridden");
        Require(editor.SetNodeOverride(object, 1, Transform{}), "Returning to source clears the edit");
        Require(object.nodeOverrides.empty() && GetModelLinkStatus(object, true) == ModelLinkStatus::Linked,
            "Identity adjustment leaves the instance linked without overrides");
        Require(editor.SetNodeOverride(object, 1, offset), "Add the edit again");
        MaterialDisplacement height;
        height.enabled = true;
        height.imageIndex = 0;
        Require(editor.SetDisplacement(object, {{0, height}}), "Apply a material override");
        Require(editor.RevertModelOverrides(object, 42), "Revert both kinds of override");
        Require(object.nodeOverrides.empty() && object.displacement.empty(), "Revert clears both kinds of override");
        Require(editor.Undo(scene) && scene.FindObject(id)->nodeOverrides.contains(1) &&
            !scene.FindObject(id)->displacement.empty(), "One undo restores both kinds of override");
        Require(editor.Redo(scene) && scene.FindObject(id)->nodeOverrides.empty() &&
            scene.FindObject(id)->displacement.empty(), "One redo reverts both kinds of override");

        auto& unresolved = *scene.FindObject(id);
        unresolved.unresolvedSourceOverrides.emplace();
        unresolved.unresolvedSourceOverrides->nodes[1] = offset;
        Require(GetModelLinkStatus(unresolved, true) == ModelLinkStatus::Incompatible &&
            GetModelLinkStatus(unresolved, false) == ModelLinkStatus::Missing, "Missing and incompatible are distinct");
        Require(editor.RevertModelOverrides(unresolved, 43) && unresolved.sourceRevision == 43 &&
            !unresolved.unresolvedSourceOverrides, "Reverting adopts the loaded revision");
        Require(editor.Undo(scene), "Undo unresolved revert");
        const auto& restored = *scene.FindObject(id);
        Require(restored.sourceRevision == 42 && restored.nodeOverrides.empty() &&
            restored.unresolvedSourceOverrides && restored.unresolvedSourceOverrides->nodes.contains(1),
            "Undo restores the suspended edit without applying it to current geometry");
    }

    void DetachedModelReplacement()
    {
        SandboxScene scene;
        auto& object = scene.Objects().front();
        object.modelPath = "models/Helmet/Helmet.gltf";
        object.sourceRevision = 42;
        Transform offset;
        offset.scale = {2, 2, 2};
        object.nodeOverrides[1] = offset;
        const auto id = object.id;
        scene.SetObjectVisible(id, false);
        SceneSelection selection;
        selection.SelectObject(id);
        auto detached = object;
        detached.modelPath = "models/Helmet_1/Helmet.gltf";
        detached.detachedModel = true;
        ObjectBatchEdit edit;
        edit.beforeSelection = selection;
        edit.afterSelection = selection;
        edit.edits.emplace_back(ObjectRemovalEdit{object, 0, false});
        edit.edits.emplace_back(ObjectCreationEdit{detached, 0, false});
        SceneEditHistory history;
        Require(history.ApplyObjectBatch(scene, std::move(edit), &selection), "Detach replaces the same instance");
        const auto saved = DeserializeSceneDocument(SerializeSceneDocument(scene.ToDocument()));
        SandboxScene reopened(saved);
        const auto& restored = *reopened.FindObject(id);
        Require(GetModelLinkStatus(restored, true) == ModelLinkStatus::Detached &&
            restored.modelPath == detached.modelPath && restored.sourceRevision == 42 &&
            restored.nodeOverrides.contains(1) && !reopened.IsObjectVisible(id),
            "Scene round trip retains detached model reference, revision, edits, and visibility");
        Require(history.Undo(scene, &selection) && !scene.FindObject(id)->detachedModel &&
            scene.FindObject(id)->modelPath == "models/Helmet/Helmet.gltf" && selection.IsObjectSelected(id),
            "A single undo restores the original link and selection");
        Require(history.Redo(scene, &selection) && scene.FindObject(id)->detachedModel &&
            scene.FindObject(id)->modelPath == detached.modelPath, "Redo restores the same project copy");
    }

    void SuppressNodeHistory()
    {
        auto asset = Asset();
        asset.sourceRevision = 42;
        ModelNodeQuery query{asset};
        SandboxScene scene;
        auto& object = scene.Objects().front();
        object.modelPath = "models/Helmet.gltf";
        object.sourceRevision = asset.sourceRevision;
        Transform adjustment;
        adjustment.position = {0, 3, 0};
        object.nodeOverrides[1] = adjustment;
        const auto id = object.id;

        SceneSelection selection;
        selection.SelectNode(id, 1, object.modelPath);
        SceneTransformEditor editor;
        const auto target = *selection.SelectedNode();
        Require(editor.SetNodeSuppressed(scene, selection, target, true) &&
            selection.IsObjectSelected(id), "Suppress a node and select its instance");
        const auto& suppressed = *scene.FindObject(id);
        Require(suppressed.modelPath == target.modelReference && !suppressed.detachedModel &&
            GetModelLinkStatus(suppressed, true) == ModelLinkStatus::Overridden,
            "Node suppression stays linked to the same model");
        Require(!query.WorldBounds(1,glm::mat4{1},suppressed.nodeOverrides) &&
            query.ModelBounds(suppressed.nodeOverrides)->minimum.x == 14.0f &&
            !query.Pick(asset,{{10.2f,3.2f,5},{0,0,-1}},glm::mat4{1},suppressed.nodeOverrides),
            "Suppressed geometry does not affect bounds or picking");
        Require(query.WorldBounds(1,glm::mat4{1}).has_value(),
            "The same node remains visible for instances without the override");

        SandboxScene reopened(DeserializeSceneDocument(SerializeSceneDocument(scene.ToDocument())));
        auto& restored = *reopened.FindObject(id);
        Require(restored.nodeOverrides.IsSuppressed(1) && restored.nodeOverrides.contains(1),
            "Scene round trip keeps suppression and the node transform for restoration");
        ++*asset.sourceRevision;
        Require(ValidateSourceOverrides(restored,asset,query) && !restored.nodeOverrides.IsSuppressed(1) &&
            restored.unresolvedSourceOverrides->nodes.IsSuppressed(1),
            "An incompatible revision suspends the suppression override");
        Require(editor.Undo(scene, &selection) && !scene.FindObject(id)->nodeOverrides.IsSuppressed(1) &&
            selection.IsNodeSelected(id, 1), "One undo restores the selected node");
        Require(editor.Redo(scene, &selection) && scene.FindObject(id)->nodeOverrides.IsSuppressed(1),
            "Redo reapplies node suppression");
        Require(editor.SetNodeSuppressed(scene, selection, target, false) &&
            !scene.FindObject(id)->nodeOverrides.IsSuppressed(1) &&
            scene.FindObject(id)->nodeOverrides.contains(1), "Restoring one node preserves its transform override");
        Require(editor.Undo(scene, &selection) && scene.FindObject(id)->nodeOverrides.IsSuppressed(1),
            "Undo restores the individual removal override");
    }

    void SceneParentingHistory()
    {
        SandboxScene scene{SceneDocument{}};
        const auto childId = scene.AddModelObject("Child", "models/model.gltf");
        const auto parentId = scene.AddModelObject("Parent", std::string{EmptyGroupReference});
        auto* child = scene.FindObject(childId);
        auto* parent = scene.FindObject(parentId);
        child->transform.position = {2, 5, 9};
        child->transform.scale = {-1, 1, 1};
        child->transform.pivot = {0.5f, 0, 0};
        child->nodeOverrides[0] = {};
        parent->transform.position = {5, 0, 0};
        const auto world = child->WorldMatrix();
        SceneEditHistory history;
        Require(history.ReparentObject(scene, childId, parentId).empty(), "Reparent succeeds");
        child = scene.FindObject(childId);
        parent = scene.FindObject(parentId);
        Require(child->parentId == parentId && child->nodeOverrides.contains(0) &&
            Near(glm::vec3{child->WorldMatrix()[3]}, glm::vec3{world[3]}),
            "Reparent keeps world placement and imported-node overrides");
        Require(!history.ReparentObject(scene, parentId, childId).empty(), "Cycle is rejected");

        parent->transform.position.x += 4;
        RefreshSceneObjectTransforms(scene.Objects());
        Require(Near(glm::vec3{child->WorldMatrix()[3]}, glm::vec3{world[3]} + glm::vec3{4,0,0}),
            "Moving the parent moves the child");
        const auto moved = child->WorldMatrix();
        Require(history.ReparentObject(scene, childId, std::nullopt).empty(), "Unparent succeeds");
        child = scene.FindObject(childId);
        Require(!child->parentId && Near(glm::vec3{child->WorldMatrix()[3]}, glm::vec3{moved[3]}),
            "Unparent preserves world placement");
        Require(history.Undo(scene), "Undo unparent succeeds");
        child = scene.FindObject(childId);
        parent = scene.FindObject(parentId);
        Require(child->parentId == parentId &&
            Near(glm::vec3{child->WorldMatrix()[3]}, glm::vec3{moved[3]}), "Undo restores the parent and local transform");
        SandboxScene reopened(DeserializeSceneDocument(SerializeSceneDocument(scene.ToDocument())));
        Require(reopened.FindObject(childId)->parentId == parentId &&
            Near(glm::vec3{reopened.FindObject(childId)->WorldMatrix()[3]}, glm::vec3{moved[3]}),
            "Hierarchy and world placement survive save and reopen");

        auto invalid = scene.ToDocument();
        invalid.objects.front().parentId = 999;
        Require(ValidateSceneDocument(invalid).has_value(), "Missing parent is rejected when loading");
        invalid.objects.front().parentId = childId;
        Require(ValidateSceneDocument(invalid).has_value(), "Self-parenting is rejected when loading");
        parent->transform.scale = {2, 1, 1};
        child->transform.rotationRadians.z = glm::radians(45.0f);
        RefreshSceneObjectTransforms(scene.Objects());
        const auto sheared = child->WorldMatrix();
        Require(!history.ReparentObject(scene, childId, std::nullopt).empty() &&
            child->parentId == parentId && child->WorldMatrix() == sheared,
            "Unparent rejects shear without changing the child");
    }

    void EmptyGroupHistory()
    {
        SandboxScene scene{SceneDocument{}};
        SceneSelection selection;
        SceneTransformEditor editor;
        Require(editor.CreateEmptyGroup(scene, selection, {2, 3, 4}), "Create an empty group");
        const auto id = *selection.SelectedObjectId();
        const auto* group = scene.FindObject(id);
        Require(group && group->modelPath == EmptyGroupReference && Near(group->transform.position, {2, 3, 4}),
            "Group is selected and stores an independent transform without a model asset");
        Require(!editor.RenameObject(scene, id, "   ") && editor.RenameObject(scene, id, "Room furniture"),
            "Group accepts a nonempty name");
        SandboxScene reopened(DeserializeSceneDocument(SerializeSceneDocument(scene.ToDocument())));
        Require(reopened.FindObject(id)->name == "Room furniture" &&
            reopened.FindObject(id)->modelPath == EmptyGroupReference, "Group name and type survive reopen");
        Require(editor.Undo(scene, &selection) && scene.FindObject(id)->name == "Group",
            "Undo restores the previous group name");
        Require(editor.Undo(scene, &selection) && !scene.FindObject(id), "Undo removes the created group");
        Require(editor.Redo(scene, &selection) && selection.IsObjectSelected(id) &&
            editor.Redo(scene, &selection) && scene.FindObject(id)->name == "Room furniture",
            "Redo restores the same group ID, selection, and name");

        Require(editor.CreateEmptyGroup(scene, selection, {0, 0, 0}, id), "Create a child group");
        const auto child = *selection.SelectedObjectId();
        Require(scene.FindObject(child)->parentId == id &&
            Near(glm::vec3{scene.FindObject(child)->WorldMatrix()[3]}, {2, 3, 4}),
            "Child group starts at the parent origin");
        Require(editor.Undo(scene, &selection) && !scene.FindObject(child) && selection.IsObjectSelected(id),
            "Undo removes the child and restores the previous selection");
        Require(editor.Redo(scene, &selection) && selection.IsObjectSelected(child) &&
            scene.FindObject(child)->parentId == id, "Redo restores the child and parent link");
    }

    void HistoryAndPersistence()
    {
        SandboxScene scene;auto& object=scene.Objects().front();object.modelPath="assets/model.glb";
        const auto id=object.id;SceneSelection selection;selection.SelectNode(id,1,object.modelPath);
        SceneTransformEditor editor;Transform value;value.position={2,3,4};value.scale={-1,2,3};
        Require(editor.SetNodeOverride(object,1,value),"Apply node adjustment");
        Require(editor.CanUndo() && object.nodeOverrides.contains(1),"Adjustment records history");
        Require(editor.Undo(scene,&selection) && scene.FindObject(id)->nodeOverrides.empty(),"Undo restores absence of override");
        Require(selection.SelectedNode() && selection.SelectedNode()->nodeIndex==1,"Undo retains node selection");
        Require(editor.Redo(scene,&selection) && Near(scene.FindObject(id)->nodeOverrides.at(1).position,{2,3,4}),"Redo restores adjustment");
        Require(editor.SetNodeOverride(*scene.FindObject(id),1,std::nullopt),"Reset removes override");
        Require(editor.Undo(scene) && scene.FindObject(id)->nodeOverrides.contains(1),"Reset is undoable");
        const auto serialized=SerializeSceneDocument(scene.ToDocument());
        const auto restored=DeserializeSceneDocument(serialized);
        Require(restored.version==CurrentSceneDocumentVersion && restored.objects.front().nodeOverrides.size()==1,"Scene schema persists node overrides");
        SandboxScene loaded(restored);Require(Near(loaded.Objects().front().nodeOverrides.at(1).scale,{-1,2,3}),"Round trip preserves mirrored scale");
        Require(SerializeSceneDocument(loaded.ToDocument())==serialized,"Canonical serialization stabilizes dirty tracking");
        auto old=nlohmann::json::parse(serialized);old["version"]=4;old["objects"][0].erase("nodeOverrides");
        Require(DeserializeSceneDocument(old.dump()).objects.front().nodeOverrides.empty(),"Version 4 files migrate with no overrides");
        auto duplicate=nlohmann::json::parse(serialized);duplicate["objects"][0]["nodeOverrides"].push_back(duplicate["objects"][0]["nodeOverrides"][0]);
        bool rejected=false;try{static_cast<void>(DeserializeSceneDocument(duplicate.dump()));}catch(const std::exception&){rejected=true;}
        Require(rejected,"Duplicate override indices are rejected");
        auto invalid=restored;invalid.objects[0].nodeOverrides.at(1).scale.x=0;
        Require(ValidateSceneDocument(invalid).has_value(),"Zero node scale is rejected on load");
        value.position.x=std::numeric_limits<float>::quiet_NaN();
        Require(!editor.SetNodeOverride(*scene.FindObject(id),1,value),"Nonfinite editing values are rejected");
        selection.SelectObject(id);Require(editor.DuplicateSelection(scene,selection),"Model with overrides duplicates");
        const auto copyId=*selection.SelectedObjectId();Require(scene.FindObject(copyId)->nodeOverrides.size()==1,"Duplicate owns a copy of node overrides");
        Transform copyEdit;copyEdit.position={9,9,9};Require(editor.SetNodeOverride(*scene.FindObject(copyId),1,copyEdit),"Edit duplicate");
        Require(Near(scene.FindObject(id)->nodeOverrides.at(1).position,{2,3,4}),"Duplicate edits leave original untouched");
        Require(editor.Undo(scene) && Near(scene.FindObject(copyId)->nodeOverrides.at(1).position,{2,3,4}),"Undo duplicate edit");
        Require(editor.Undo(scene,&selection) && !scene.FindObject(copyId),"Undo duplication");
        Require(editor.Redo(scene,&selection) && scene.FindObject(copyId)->nodeOverrides.size()==1,"Redo duplication preserves node state");
        Require(editor.DeleteSelection(scene,selection) && !scene.FindObject(copyId),"Delete model carrying node overrides");
        Require(editor.Undo(scene,&selection) && scene.FindObject(copyId)->nodeOverrides.size()==1 &&
            Near(scene.FindObject(copyId)->nodeOverrides.at(1).position,{2,3,4}),"Undo deletion restores node overrides through entity moves");
        Require(editor.Redo(scene,&selection) && !scene.FindObject(copyId),"Redo deletion retains valid history");
    }
}
int main()
{
    try {StorageAndMoves();Geometry();SourceRevisionValidation();RevertSourceOverrides();DetachedModelReplacement();SuppressNodeHistory();EmptyGroupHistory();SceneParentingHistory();HistoryAndPersistence();}
    catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
    std::cout<<"Node overrides: hierarchy, bounds, picking, instance isolation, history and persistence passed\n";
}
