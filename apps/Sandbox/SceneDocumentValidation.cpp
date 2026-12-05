#include "SceneCameraValidation.hpp"
#include "SceneDocumentValidation.hpp"
#include "SceneHierarchyTransforms.hpp"
#include "SceneAssetPath.hpp"
#include "SceneLightValidation.hpp"
#include "SceneRenderingValidation.hpp"

#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>

namespace ForgeSim::Sandbox
{
    namespace
    {
        using Error = SceneDocumentValidationError;

        [[nodiscard]] bool IsFinite(const glm::vec3& value)
        {
            return std::isfinite(value.x) &&
                std::isfinite(value.y) &&
                std::isfinite(value.z);
        }

        [[nodiscard]] std::optional<Error> ValidateTransform(
            const Transform& transform,
            const std::string& property)
        {
            if (!IsFinite(transform.pivot))
            {
                return Error{property + ".pivot", "Pivot components must be finite."};
            }

            if (!IsFinite(transform.position))
            {
                return Error{
                    property + ".position",
                    "Position components must be finite."
                };
            }

            if (!IsFinite(transform.rotationRadians))
            {
                return Error{
                    property + ".rotationRadians",
                    "Rotation components must be finite."
                };
            }

            if (!IsFinite(transform.scale) ||
                transform.scale.x == 0.0f ||
                transform.scale.y == 0.0f ||
                transform.scale.z == 0.0f)
            {
                return Error{
                    property + ".scale",
                    "Scale components must be finite and nonzero."
                };
            }

            return std::nullopt;
        }

        template<typename Light>
        [[nodiscard]] std::optional<Error> ValidateDocumentLight(
            const Light& light,
            const std::string& property,
            std::unordered_set<SceneLightId>& lightIds)
        {
            if (light.id == InvalidSceneLightId)
            {
                return Error{
                    property + ".id",
                    "Light ID must be nonzero."
                };
            }

            if (!lightIds.insert(light.id).second)
            {
                return Error{
                    property + ".id",
                    "Light ID is already used by another light."
                };
            }

            if (const auto error = ValidateLight(light))
            {
                return Error{
                    property + "." + std::string{ error->property },
                    std::string{ error->message }
                };
            }

            return std::nullopt;
        }
    }

    std::optional<SceneDocumentValidationError>
        ValidateSceneDocument(const SceneDocument& document)
    {
        if (document.version != CurrentSceneDocumentVersion)
        {
            return Error{
                "version",
                "Unsupported scene document version: " +
                    std::to_string(document.version) + "."
            };
        }

        if (document.name.empty())
        {
            return Error{
                "name",
                "Scene name must not be empty."
            };
        }

        if (document.camera)
        {
            if (const auto error = ValidateSceneCamera(*document.camera))
            {
                return Error{
                    "camera." + std::string{ error->property },
                    std::string{ error->message }
                };
            }
        }

        std::unordered_set<std::string> bookmarkNames;
        for (std::size_t index = 0; index < document.cameraBookmarks.size(); ++index)
        {
            const auto& bookmark = document.cameraBookmarks[index];
            const std::string property = "cameraBookmarks[" + std::to_string(index) + "]";
            if (const auto error = ValidateCameraBookmarkName(bookmark.name))
            {
                return Error{ property + ".name", std::string{ error->message } };
            }
            if (!bookmarkNames.insert(bookmark.name).second)
            {
                return Error{ property + ".name", "Bookmark name already exists." };
            }
            if (const auto error = ValidateSceneCamera(bookmark.camera))
            {
                return Error{ property + ".camera." + std::string{ error->property },
                    std::string{ error->message } };
            }
        }

        if (document.cameraMovementSpeed)
            if (const auto error = ValidateCameraMovementSpeed(*document.cameraMovementSpeed))
                return Error{std::string{error->property}, std::string{error->message}};

        if (const auto error = ValidateSceneRendering(document.rendering))
        {
            return Error{
                "rendering." + std::string{ error->property },
                std::string{ error->message }
            };
        }

        std::unordered_set<std::uint64_t> objectIds;

        for (std::size_t index = 0;
            index < document.objects.size();
            ++index)
        {
            const SceneObjectData& object =
                document.objects[index];

            const std::string property =
                "objects[" + std::to_string(index) + "]";

            if (object.id == 0)
            {
                return Error{
                    property + ".id",
                    "Object ID must be nonzero."
                };
            }

            if (!objectIds.insert(object.id).second)
            {
                return Error{
                    property + ".id",
                    "Object ID is already used by another object."
                };
            }

            if (object.name.empty())
            {
                return Error{
                    property + ".name",
                    "Object name must not be empty."
                };
            }

            if (auto error = ValidateTransform(
                object.transform,
                property + ".transform"))
            {
                return error;
            }

            for (const auto& [node, transform] : object.nodeOverrides)
            {
                const auto field = property + ".nodeOverrides[" + std::to_string(node) + "]";
                if (const auto error = ValidateTransform(transform, field)) return error;
                if (!ValidNodeOverride(transform)) return Error{field, "Node adjustment matrix must be finite."};
            }
            for (const auto& [material, displacement] : object.displacement)
            {
                try { ValidateMaterialDisplacement(displacement); }
                catch (const std::exception& error)
                { return Error{property + ".displacement[" + std::to_string(material) + "]", error.what()}; }
            }
            if (object.modelPath == EmptyGroupReference && (object.detachedModel || object.sourceRevision ||
                object.sourceBindingRevision || !object.nodeOverrides.empty() || !object.displacement.empty()))
                return Error{property + ".modelPath", "An empty group cannot contain model source or override data."};
            if (object.detachedModel && object.modelPath == BuiltinCubeReference)
                return Error{property + ".detachedModel", "Detached models require an independent project asset."};
            if (!IsValidSceneAssetPath(object.modelPath))
            {
                return Error{
                    property + ".modelPath",
                    "Model path must be project-relative, use forward "
                    "slashes, and contain no empty, '.' or '..' components."
                };
            }
        }

        try
        {
            VisitSceneParents(std::span{document.objects}, [](const auto&, const auto*) {});
        }
        catch (const std::invalid_argument& error)
        {
            return Error{"objects.parentId", error.what()};
        }

        if (document.rendering.orbitObjectId && !objectIds.contains(*document.rendering.orbitObjectId))
            return Error{"rendering.orbitObjectId", "Orbit target must name an existing object."};

        std::unordered_set<SceneLightId> lightIds;

        if (document.hasDirectionalLight)
            if (auto error = ValidateDocumentLight(document.directionalLight, "directionalLight", lightIds))
                return error;

        for (std::size_t index = 0;
            index < document.pointLights.size();
            ++index)
        {
            if (auto error = ValidateDocumentLight(
                document.pointLights[index],
                "pointLights[" + std::to_string(index) + "]",
                lightIds))
            {
                return error;
            }
        }

        for (std::size_t index = 0;
            index < document.spotLights.size();
            ++index)
        {
            if (auto error = ValidateDocumentLight(
                document.spotLights[index],
                "spotLights[" + std::to_string(index) + "]",
                lightIds))
            {
                return error;
            }
        }

        const auto validateHiddenIds = [](const auto& hidden, const auto& known,
            const char* property) -> std::optional<Error>
        {
            std::unordered_set<std::uint64_t> seen;
            for (std::size_t index = 0; index < hidden.size(); ++index)
            {
                const std::string entry = std::string(property) + "[" + std::to_string(index) + "]";
                if (!known.contains(hidden[index])) return Error{entry, "Visibility references an unknown ID."};
                if (!seen.insert(hidden[index]).second) return Error{entry, "Duplicate visibility ID."};
            }
            return std::nullopt;
        };
        if (const auto error = validateHiddenIds(document.hiddenObjectIds, objectIds,
            "editorVisibility.hiddenObjectIds")) return error;
        if (const auto error = validateHiddenIds(document.hiddenLightIds, lightIds,
            "editorVisibility.hiddenLightIds")) return error;

        return std::nullopt;
    }
}