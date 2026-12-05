#include "SceneSerializer.hpp"
#include "SceneDocumentValidation.hpp"

#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace ForgeSim::Sandbox
{
    namespace
    {
        using Json = nlohmann::json;

        [[nodiscard]] Json WriteVector(const glm::vec3& value)
        {
            return Json::array({
                value.x,
                value.y,
                value.z
                });
        }

        [[nodiscard]] Json WriteTransform(
            const Transform& transform)
        {
            return Json{
                { "position", WriteVector(transform.position) },
                {
                    "rotationRadians",
                    WriteVector(transform.rotationRadians)
                },
                { "scale", WriteVector(transform.scale) },
                { "pivot", WriteVector(transform.pivot) }
            };
        }

        [[nodiscard]] Json WriteCamera(const SceneCameraData& camera)
        {
            Json result{
                { "position", WriteVector(camera.position) },
                {
                    "forwardDirection",
                    WriteVector(camera.forwardDirection)
                },
                { "upDirection", WriteVector(camera.upDirection) },
                {
                    "verticalFieldOfViewRadians",
                    camera.verticalFieldOfViewRadians
                },
                { "nearClippingPlane", camera.nearClippingPlane },
                { "farClippingPlane", camera.farClippingPlane }
            };
            result["referenceViewport"] = camera.referenceViewport
                ? Json{ { "width", camera.referenceViewport->width },
                    { "height", camera.referenceViewport->height } }
                : Json(nullptr);
            return result;
        }

        [[nodiscard]] Json WriteDirectionalShadows(
            const DirectionalShadowSettings& settings)
        {
            return Json{
                { "enabled", settings.enabled },
                { "filteringEnabled", settings.filteringEnabled },
                { "minimumBias", settings.minimumBias },
                { "slopeBias", settings.slopeBias }
            };
        }

        [[nodiscard]] Json WriteRendering(
            const SceneRenderingSettings& settings)
        {
            return Json{
                {
                    "backgroundColor",
                    WriteVector(settings.backgroundColor)
                },
                { "viewport", {
                    { "showReferenceGrid", settings.viewport.showReferenceGrid },
                    { "showSceneLights", settings.viewport.showSceneLights },
                    { "showObjectBounds", settings.viewport.showObjectBounds },
                    { "showSelectionHighlight", settings.viewport.showSelectionHighlight },
                    { "showTransformGizmo", settings.viewport.showTransformGizmo }
                } },
                { "orbitObjectId", settings.orbitObjectId ? Json(*settings.orbitObjectId) : Json(nullptr) },
                { "exposure", settings.exposure },
                { "toneMapping", settings.toneMapping == SceneToneMapping::Standard ? "standard" : "acesApproximation" },
                {
                    "environmentIntensity",
                    settings.environmentIntensity
                },
                {
                    "showEnvironmentBackground",
                    settings.showEnvironmentBackground
                },
                {
                    "directionalShadows",
                    WriteDirectionalShadows(settings.directionalShadows)
                },
                { "environment", {
                    { "flipVertical", settings.flipEnvironmentVertically },
                    { "backgroundFaceSize", settings.backgroundFaceSize },
                    { "source",
                        settings.environmentSource == SceneEnvironmentSource::BundledStudio
                            ? "bundledStudio"
                            : settings.environmentSource == SceneEnvironmentSource::BundledSky
                                ? "bundledSky"
                                : settings.environmentSource == SceneEnvironmentSource::None
                                    ? "none"
                                    : "projectAsset" 
                    },
                    { "asset", settings.environmentSource == SceneEnvironmentSource::ProjectAsset
                        ? Json(settings.environmentAsset) : Json(nullptr) }
                } },
            };
        }

        [[nodiscard]] Json WriteObject(
            const SceneObjectData& object)
        {
            Json overrides = Json::array();
            for (const auto& [node, transform] : object.nodeOverrides)
                overrides.push_back({{"nodeIndex", node}, {"transform", WriteTransform(transform)}});
            Json displacement = Json::array();
            for (const auto& [material, value] : object.displacement)
                displacement.push_back({{"materialIndex",material},{"enabled",value.enabled},
                    {"imageIndex",value.imageIndex ? Json(*value.imageIndex) : Json(nullptr)},
                    {"heightAsset",value.heightAsset},{"channel",value.channel},{"scale",value.scale},
                    {"midlevel",value.midlevel},{"subdivisions",value.subdivisions},{"inverted",value.inverted},
                    {"stitchSeams",value.stitchSeams},{"wrapU",static_cast<int>(value.wrapU)},
                    {"wrapV",static_cast<int>(value.wrapV)},
                    {"uvScale",value.uvScale},{"uvOffset",value.uvOffset},{"uvRotationRadians",value.uvRotationRadians}});
            Json result{
                { "displacement", displacement },
                { "nodeOverrides", overrides },
                { "id", object.id },
                { "name", object.name },
                { "transform", WriteTransform(object.transform) },
                { "modelPath", object.modelPath }
            };
            if (!object.nodeOverrides.SuppressedNodes().empty())
                result["suppressedNodes"] = object.nodeOverrides.SuppressedNodes();
            if (object.parentId) result["parentId"] = *object.parentId;
            if (object.sourceRevision)
                result["sourceRevision"] = *object.sourceRevision;
            if (object.sourceBindingRevision)
                result["sourceBindingRevision"] = *object.sourceBindingRevision;
            if (object.detachedModel)
                result["detachedModel"] = true;
            return result;
        }

        template<typename Light>
        [[nodiscard]] Json WriteCommonLight(const Light& light)
        {
            return Json{
                { "id", light.id },
                { "enabled", light.enabled },
                { "position", WriteVector(light.position) },
                { "color", WriteVector(light.color) },
                { "intensity", light.intensity }
            };
        }

        [[nodiscard]] Json WriteLight(
            const DirectionalLight& light)
        {
            Json result = WriteCommonLight(light);

            result["directionToLight"] =
                WriteVector(light.directionToLight);

            return result;
        }

        [[nodiscard]] Json WriteLight(const PointLight& light)
        {
            Json result = WriteCommonLight(light);

            result["range"] = light.range;

            return result;
        }

        [[nodiscard]] Json WriteLight(const SpotLight& light)
        {
            Json result = WriteCommonLight(light);

            result["emissionDirection"] =
                WriteVector(light.emissionDirection);

            result["range"] = light.range;

            result["innerConeAngleRadians"] =
                light.innerConeAngleRadians;

            result["outerConeAngleRadians"] =
                light.outerConeAngleRadians;

            return result;
        }

        [[noreturn]] void ReadError(
            const std::string& property,
            const std::string& message)
        {
            throw std::invalid_argument(
                "Cannot deserialize scene document at '" +
                property + "': " + message);
        }

        [[nodiscard]] const Json& ReadMember(
            const Json& object,
            const char* name,
            const std::string& parent)
        {
            if (!object.is_object())
            {
                ReadError(parent, "Expected an object.");
            }

            const std::string property =
                parent.empty()
                ? std::string{ name }
            : parent + "." + name;

            const auto iterator = object.find(name);

            if (iterator == object.end())
            {
                ReadError(property, "Required field is missing.");
            }

            return *iterator;
        }

        [[nodiscard]] const Json& ReadArray(
            const Json& value,
            const std::string& property)
        {
            if (!value.is_array())
            {
                ReadError(property, "Expected an array.");
            }

            return value;
        }

        [[nodiscard]] std::string ReadString(
            const Json& value,
            const std::string& property)
        {
            if (!value.is_string())
            {
                ReadError(property, "Expected a string.");
            }

            return value.get<std::string>();
        }

        [[nodiscard]] bool ReadBool(
            const Json& value,
            const std::string& property)
        {
            if (!value.is_boolean())
            {
                ReadError(property, "Expected a boolean.");
            }

            return value.get<bool>();
        }

        [[nodiscard]] std::uint64_t ReadUnsigned(
            const Json& value,
            const std::string& property)
        {
            // Test unsigned first: positive JSON integers may occupy
            // the full uint64_t range.
            if (value.is_number_unsigned())
            {
                return value.get<std::uint64_t>();
            }

            if (value.is_number_integer())
            {
                const auto number = value.get<std::int64_t>();

                if (number >= 0)
                {
                    return static_cast<std::uint64_t>(number);
                }
            }

            ReadError(
                property,
                "Expected a nonnegative integer within uint64_t range.");
        }

        [[nodiscard]] float ReadFloat(
            const Json& value,
            const std::string& property)
        {
            if (!value.is_number())
            {
                ReadError(property, "Expected a number.");
            }

            const double number = value.get<double>();

            constexpr double maximum =
                static_cast<double>(
                    std::numeric_limits<float>::max());

            if (!std::isfinite(number) ||
                number < -maximum ||
                number > maximum)
            {
                ReadError(
                    property,
                    "Number must be finite and within float range.");
            }

            return static_cast<float>(number);
        }

        [[nodiscard]] glm::vec3 ReadVector(
            const Json& value,
            const std::string& property)
        {
            if (!value.is_array() || value.size() != 3)
            {
                ReadError(
                    property,
                    "Expected an array of exactly three numbers.");
            }

            return glm::vec3{
                ReadFloat(value[0], property + "[0]"),
                ReadFloat(value[1], property + "[1]"),
                ReadFloat(value[2], property + "[2]")
            };
        }

        [[nodiscard]] Transform ReadTransform(
            const Json& value,
            const std::string& property)
        {
            return Transform{
                .position = ReadVector(
                    ReadMember(value, "position", property),
                    property + ".position"),

                .rotationRadians = ReadVector(
                    ReadMember(value, "rotationRadians", property),
                    property + ".rotationRadians"),

                .scale = ReadVector(
                    ReadMember(value, "scale", property),
                    property + ".scale"),

                .pivot = value.contains("pivot")
                    ? ReadVector(value.at("pivot"), property + ".pivot")
                    : glm::vec3{0.0f}
            };
        }

        [[nodiscard]] SceneCameraData ReadCamera(
            const Json& value,
            const std::string& property)
        {
            SceneCameraData camera{
                .position = ReadVector(
                    ReadMember(value, "position", property),
                    property + ".position"),

                .forwardDirection = ReadVector(
                    ReadMember(value, "forwardDirection", property),
                    property + ".forwardDirection"),

                .upDirection = ReadVector(
                    ReadMember(value, "upDirection", property),
                    property + ".upDirection"),

                .verticalFieldOfViewRadians = ReadFloat(
                    ReadMember(value, "verticalFieldOfViewRadians", property),
                    property + ".verticalFieldOfViewRadians"),

                .nearClippingPlane = ReadFloat(
                    ReadMember(value, "nearClippingPlane", property),
                    property + ".nearClippingPlane"),

                .farClippingPlane = ReadFloat(
                    ReadMember(value, "farClippingPlane", property),
                    property + ".farClippingPlane")
            };
            const auto extent = value.find("referenceViewport");
            if (extent != value.end() && !extent->is_null())
            {
                const auto width = ReadUnsigned(
                    ReadMember(*extent, "width", property + ".referenceViewport"),
                    property + ".referenceViewport.width");
                const auto height = ReadUnsigned(
                    ReadMember(*extent, "height", property + ".referenceViewport"),
                    property + ".referenceViewport.height");
                if (width == 0 || width > std::numeric_limits<std::uint32_t>::max())
                    ReadError(property + ".referenceViewport.width", "Expected a positive uint32 dimension.");
                if (height == 0 || height > std::numeric_limits<std::uint32_t>::max())
                    ReadError(property + ".referenceViewport.height", "Expected a positive uint32 dimension.");
                camera.referenceViewport = SceneCaptureExtent{
                    static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height) };
            }
            return camera;
        }

        [[nodiscard]] DirectionalShadowSettings ReadDirectionalShadows(
            const Json& value,
            const std::string& property)
        {
            return DirectionalShadowSettings{
                .enabled = ReadBool(
                    ReadMember(value, "enabled", property),
                    property + ".enabled"),

                .filteringEnabled = ReadBool(
                    ReadMember(value, "filteringEnabled", property),
                    property + ".filteringEnabled"),

                .minimumBias = ReadFloat(
                    ReadMember(value, "minimumBias", property),
                    property + ".minimumBias"),

                .slopeBias = ReadFloat(
                    ReadMember(value, "slopeBias", property),
                    property + ".slopeBias")
            };
        }

        [[nodiscard]] SceneRenderingSettings ReadRendering(
            const Json& value,
            const std::string& property)
        {
            SceneRenderingSettings settings{
                .backgroundColor = ReadVector(
                    ReadMember(value, "backgroundColor", property),
                    property + ".backgroundColor"),

                .exposure = ReadFloat(
                    ReadMember(value, "exposure", property),
                    property + ".exposure"),

                .environmentIntensity = ReadFloat(
                    ReadMember(value, "environmentIntensity", property),
                    property + ".environmentIntensity"),

                .showEnvironmentBackground = ReadBool(
                    ReadMember(value, "showEnvironmentBackground", property),
                    property + ".showEnvironmentBackground")
            };

            if (const auto toneMapping = value.find("toneMapping"); toneMapping != value.end())
            {
                const auto mode = ReadString(*toneMapping, property + ".toneMapping");
                if (mode == "standard") settings.toneMapping = SceneToneMapping::Standard;
                else if (mode != "acesApproximation")
                    ReadError(property + ".toneMapping", "Unknown tone mapping mode.");
            }

            if (const auto viewport = value.find("viewport"); viewport != value.end())
            {
                const std::string parent = property + ".viewport";
                if (!viewport->is_object()) ReadError(parent, "Expected an object.");
                if (const auto item = viewport->find("showReferenceGrid"); item != viewport->end())
                    settings.viewport.showReferenceGrid = ReadBool(*item, parent + ".showReferenceGrid");
                if (const auto item = viewport->find("showSceneLights"); item != viewport->end())
                    settings.viewport.showSceneLights = ReadBool(*item, parent + ".showSceneLights");
                if (const auto item = viewport->find("showObjectBounds"); item != viewport->end())
                    settings.viewport.showObjectBounds = ReadBool(*item, parent + ".showObjectBounds");
                if (const auto item = viewport->find("showSelectionHighlight"); item != viewport->end())
                    settings.viewport.showSelectionHighlight = ReadBool(*item, parent + ".showSelectionHighlight");
                if (const auto item = viewport->find("showTransformGizmo"); item != viewport->end())
                    settings.viewport.showTransformGizmo = ReadBool(*item, parent + ".showTransformGizmo");
            }

            if (const auto orbit = value.find("orbitObjectId"); orbit != value.end() && !orbit->is_null())
                settings.orbitObjectId = ReadUnsigned(*orbit, property + ".orbitObjectId");

            const auto shadows = value.find("directionalShadows");

            if (shadows != value.end())
            {
                settings.directionalShadows = ReadDirectionalShadows(
                    *shadows,
                    property + ".directionalShadows");
            }

            const auto environment = value.find("environment");
            if (environment != value.end())
            {
                const std::string parent = property + ".environment";
                if (const auto size = environment->find("backgroundFaceSize"); size != environment->end())
                {
                    const auto pixels = ReadUnsigned(*size, parent + ".backgroundFaceSize");
                    if (pixels > std::numeric_limits<std::uint32_t>::max() ||
                        !EnvironmentBackgroundQuality::Supported(static_cast<std::uint32_t>(pixels)))
                        ReadError(parent + ".backgroundFaceSize", "Expected 512, 1024 or 2048 pixels per face.");
                    settings.backgroundFaceSize = static_cast<std::uint32_t>(pixels);
                }
                if (const auto flip=environment->find("flipVertical"); flip!=environment->end())
                    settings.flipEnvironmentVertically=ReadBool(*flip,parent + ".flipVertical");
                const std::string source = ReadString(
                    ReadMember(*environment, "source", parent), parent + ".source");
                const Json& asset = ReadMember(*environment, "asset", parent);
                if (source == "projectAsset")
                {
                    settings.environmentSource = SceneEnvironmentSource::ProjectAsset;
                    settings.environmentAsset = ReadString(asset, parent + ".asset");
                }
                else
                {
                    if (source == "bundledStudio")
                        settings.environmentSource = SceneEnvironmentSource::BundledStudio;
                    else if (source == "bundledSky")
                        settings.environmentSource = SceneEnvironmentSource::BundledSky;
                    else if (source == "none")
                        settings.environmentSource = SceneEnvironmentSource::None;
                    else
                        ReadError(parent + ".source", "Unknown environment source.");
                    if (!asset.is_null())
                        ReadError(parent + ".asset", "Expected null for a non-project environment.");
                }
            }
            return settings;
        }

        [[nodiscard]] SceneObjectData ReadObject(
            const Json& value,
            const std::string& property)
        {
            SceneObjectData result{
                .id = ReadUnsigned(
                    ReadMember(value, "id", property),
                    property + ".id"),

                .name = ReadString(
                    ReadMember(value, "name", property),
                    property + ".name"),

                .transform = ReadTransform(
                    ReadMember(value, "transform", property),
                    property + ".transform"),

                .modelPath = ReadString(
                    ReadMember(value, "modelPath", property),
                    property + ".modelPath")
            };
            if (value.contains("displacement"))
            {
                const auto& values = ReadArray(value.at("displacement"), property + ".displacement");
                for (std::size_t i = 0; i < values.size(); ++i)
                {
                    const auto field = property + ".displacement[" + std::to_string(i) + "]";
                    const auto& entry = values[i];
                    const auto member = [&](const char* name) -> const Json& { return ReadMember(entry,name,field); };
                    const auto number = [&](const char* name, std::uint64_t limit)
                    {
                        const auto numberValue = ReadUnsigned(member(name),field + "." + name);
                        if (numberValue > limit) ReadError(field + "." + name,"Value exceeds supported limit.");
                        return numberValue;
                    };
                    MaterialDisplacement height;
                    height.enabled = ReadBool(member("enabled"),field + ".enabled");
                    if (!member("imageIndex").is_null()) height.imageIndex = static_cast<std::size_t>(number("imageIndex",std::numeric_limits<std::size_t>::max()));
                    height.heightAsset = ReadString(member("heightAsset"),field + ".heightAsset");
                    height.channel = static_cast<unsigned>(number("channel",3));
                    height.scale = ReadFloat(member("scale"),field + ".scale");
                    height.midlevel = ReadFloat(member("midlevel"),field + ".midlevel");
                    height.subdivisions = static_cast<unsigned>(number("subdivisions",8));
                    height.inverted = ReadBool(member("inverted"),field + ".inverted");
                    height.stitchSeams = ReadBool(member("stitchSeams"),field + ".stitchSeams");
                    const auto readUvPair = [&](const char* name, std::array<float,2>& target)
                    {
                        if (!entry.contains(name)) return;
                        const auto& pair = ReadArray(member(name),field + "." + name);
                        if (pair.size() != 2) ReadError(field + "." + name,"Expected two UV coordinates.");
                        target = {ReadFloat(pair[0],field + "." + name + "[0]"),ReadFloat(pair[1],field + "." + name + "[1]")};
                    };
                    readUvPair("uvScale",height.uvScale);
                    readUvPair("uvOffset",height.uvOffset);
                    if (entry.contains("uvRotationRadians"))
                        height.uvRotationRadians = ReadFloat(member("uvRotationRadians"),field + ".uvRotationRadians");
                    height.wrapU = static_cast<HeightWrap>(number("wrapU",2));
                    height.wrapV = static_cast<HeightWrap>(number("wrapV",2));
                    if (!result.displacement.emplace(static_cast<std::size_t>(number("materialIndex",std::numeric_limits<std::size_t>::max())),height).second)
                        ReadError(field,"Duplicate displacement material.");
                }
            }
            if (const auto parent = value.find("parentId"); parent != value.end())
                result.parentId = ReadUnsigned(*parent, property + ".parentId");
            if (const auto detached = value.find("detachedModel"); detached != value.end())
                result.detachedModel = ReadBool(*detached, property + ".detachedModel");
            if (const auto binding = value.find("sourceBindingRevision"); binding != value.end())
                result.sourceBindingRevision = ReadUnsigned(*binding, property + ".sourceBindingRevision");
            if (const auto revision = value.find("sourceRevision"); revision != value.end())
                result.sourceRevision = ReadUnsigned(*revision, property + ".sourceRevision");
            if (const auto suppressed = value.find("suppressedNodes"); suppressed != value.end())
            {
                const auto field = property + ".suppressedNodes";
                for (const auto& entry : ReadArray(*suppressed, field))
                {
                    const auto index = ReadUnsigned(entry, field);
                    if (index > std::numeric_limits<std::size_t>::max() ||
                        !result.nodeOverrides.Suppress(static_cast<std::size_t>(index)))
                        ReadError(field, "Invalid or duplicate suppressed node index.");
                }
            }
            if (value.contains("nodeOverrides"))
            {
                const auto overridesProperty = property + ".nodeOverrides";
                const Json& overrides = ReadArray(value.at("nodeOverrides"), overridesProperty);
                for (std::size_t i=0; i<overrides.size(); ++i)
                {
                    const auto field = property + ".nodeOverrides[" + std::to_string(i) + "]";
                    const auto node = ReadUnsigned(ReadMember(overrides[i], "nodeIndex", field), field + ".nodeIndex");
                    if (node > std::numeric_limits<std::size_t>::max()) ReadError(field + ".nodeIndex", "Node index is too large.");
                    const auto transform = ReadTransform(ReadMember(overrides[i], "transform", field), field + ".transform");
                    if (!result.nodeOverrides.emplace(static_cast<std::size_t>(node), transform).second)
                        ReadError(field + ".nodeIndex", "Duplicate node override.");
                }
            }
            return result;
        }

        template<typename Light>
        [[nodiscard]] Light ReadCommonLight(
            const Json& value,
            const std::string& property)
        {
            Light light;

            light.id = ReadUnsigned(
                ReadMember(value, "id", property),
                property + ".id");

            light.enabled = ReadBool(
                ReadMember(value, "enabled", property),
                property + ".enabled");

            light.position = ReadVector(
                ReadMember(value, "position", property),
                property + ".position");

            light.color = ReadVector(
                ReadMember(value, "color", property),
                property + ".color");

            light.intensity = ReadFloat(
                ReadMember(value, "intensity", property),
                property + ".intensity");

            return light;
        }

        [[nodiscard]] DirectionalLight ReadDirectionalLight(
            const Json& value,
            const std::string& property)
        {
            DirectionalLight light =
                ReadCommonLight<DirectionalLight>(value, property);

            light.directionToLight = ReadVector(
                ReadMember(value, "directionToLight", property),
                property + ".directionToLight");

            return light;
        }

        [[nodiscard]] PointLight ReadPointLight(
            const Json& value,
            const std::string& property)
        {
            PointLight light =
                ReadCommonLight<PointLight>(value, property);

            light.range = ReadFloat(
                ReadMember(value, "range", property),
                property + ".range");

            return light;
        }

        [[nodiscard]] SpotLight ReadSpotLight(
            const Json& value,
            const std::string& property)
        {
            SpotLight light =
                ReadCommonLight<SpotLight>(value, property);

            light.emissionDirection = ReadVector(
                ReadMember(value, "emissionDirection", property),
                property + ".emissionDirection");

            light.range = ReadFloat(
                ReadMember(value, "range", property),
                property + ".range");

            light.innerConeAngleRadians = ReadFloat(
                ReadMember(value, "innerConeAngleRadians", property),
                property + ".innerConeAngleRadians");

            light.outerConeAngleRadians = ReadFloat(
                ReadMember(value, "outerConeAngleRadians", property),
                property + ".outerConeAngleRadians");

            return light;
        }
    }

    std::string SerializeSceneDocument(
        const SceneDocument& document)
    {
        if (const auto error = ValidateSceneDocument(document))
        {
            throw std::invalid_argument(
                "Cannot serialize scene document at '" +
                error->property + "': " + error->message);
        }

        Json objects = Json::array();

        for (const SceneObjectData& object : document.objects)
        {
            objects.push_back(WriteObject(object));
        }

        Json pointLights = Json::array();

        for (const PointLight& light : document.pointLights)
        {
            pointLights.push_back(WriteLight(light));
        }

        Json spotLights = Json::array();

        for (const SpotLight& light : document.spotLights)
        {
            spotLights.push_back(WriteLight(light));
        }

        Json bookmarks = Json::array();
        for (const auto& bookmark : document.cameraBookmarks)
        {
            bookmarks.push_back({ { "name", bookmark.name },
                { "camera", WriteCamera(bookmark.camera) } });
        }

        const Json root{
            { "version", document.version },
            { "name", document.name },
            {
              "camera",
                document.camera
                    ? WriteCamera(*document.camera)
                    : Json(nullptr)
            },
            { "rendering", WriteRendering(document.rendering) },
            { "cameraBookmarks", bookmarks },
            { "cameraMovementSpeed", document.cameraMovementSpeed ? Json(*document.cameraMovementSpeed) : Json(nullptr) },
            { "objects", objects },
            { "editorVisibility", {
                { "hiddenObjectIds", document.hiddenObjectIds },
                { "hiddenLightIds", document.hiddenLightIds }
            } },
            {
                "directionalLight",
                document.hasDirectionalLight ? WriteLight(document.directionalLight) : Json(nullptr)
            },
            { "pointLights", pointLights },
            { "spotLights", spotLights }
        };

        return root.dump(2) + "\n";
    }

    SceneDocument DeserializeSceneDocument(std::string_view text)
    {
        Json root;

        try
        {
            root = Json::parse(text.begin(), text.end());
        }
        catch (const Json::exception& exception)
        {
            throw std::invalid_argument(
                std::string{
                    "Cannot deserialize scene document: invalid JSON: "
                } + exception.what());
        }

        if (!root.is_object())
        {
            ReadError("root", "Expected an object.");
        }

        // Check the version before interpreting the remaining schema.
        const std::uint64_t version = ReadUnsigned(
            ReadMember(root, "version", ""),
            "version");

        if (version < 1 || version > CurrentSceneDocumentVersion)
        {
            ReadError(
                "version",
                "Unsupported scene document version: " +
                std::to_string(version) + ".");
        }

        // Older files are upgraded to the current in-memory representation.
        SceneDocument document;
        document.version = CurrentSceneDocumentVersion;

        document.name = ReadString(
            ReadMember(root, "name", ""),
            "name");

        if (version >= 2)
        {
            const Json& camera = ReadMember(root, "camera", "");

            if (!camera.is_null())
            {
                document.camera = ReadCamera(camera, "camera");
            }
        }

        const auto speed = root.find("cameraMovementSpeed");
        if (speed != root.end() && !speed->is_null())
            document.cameraMovementSpeed = ReadFloat(*speed, "cameraMovementSpeed");

        const auto bookmarks = root.find("cameraBookmarks");
        if (bookmarks != root.end())
        {
            const Json& entries = ReadArray(*bookmarks, "cameraBookmarks");
            for (std::size_t index = 0; index < entries.size(); ++index)
            {
                const std::string property = "cameraBookmarks[" + std::to_string(index) + "]";
                document.cameraBookmarks.push_back({
                    ReadString(ReadMember(entries[index], "name", property), property + ".name"),
                    ReadCamera(ReadMember(entries[index], "camera", property), property + ".camera")
                });
            }
        }

        const auto rendering = root.find("rendering");

        if (rendering != root.end())
        {
            document.rendering = ReadRendering(
                *rendering,
                "rendering");
        }

        const Json& objects = ReadArray(
            ReadMember(root, "objects", ""),
            "objects");

        document.objects.reserve(objects.size());

        for (std::size_t index = 0; index < objects.size(); ++index)
        {
            document.objects.push_back(
                ReadObject(
                    objects[index],
                    "objects[" + std::to_string(index) + "]"));
        }

        const auto& directional = ReadMember(root, "directionalLight", "");
        document.hasDirectionalLight = !directional.is_null();
        if (document.hasDirectionalLight)
            document.directionalLight = ReadDirectionalLight(directional, "directionalLight");

        const Json& pointLights = ReadArray(
            ReadMember(root, "pointLights", ""),
            "pointLights");

        document.pointLights.reserve(pointLights.size());

        for (std::size_t index = 0;
            index < pointLights.size();
            ++index)
        {
            document.pointLights.push_back(
                ReadPointLight(
                    pointLights[index],
                    "pointLights[" + std::to_string(index) + "]"));
        }

        const Json& spotLights = ReadArray(
            ReadMember(root, "spotLights", ""),
            "spotLights");

        document.spotLights.reserve(spotLights.size());

        for (std::size_t index = 0;
            index < spotLights.size();
            ++index)
        {
            document.spotLights.push_back(
                ReadSpotLight(
                    spotLights[index],
                    "spotLights[" + std::to_string(index) + "]"));
        }

        if (const auto visibility = root.find("editorVisibility"); visibility != root.end())
        {
            if (!visibility->is_object()) ReadError("editorVisibility", "Expected an object.");
            const auto readIds = [&](const char* member, auto& destination)
            {
                if (const auto ids = visibility->find(member); ids != visibility->end())
                {
                    const std::string property = std::string("editorVisibility.") + member;
                    const auto& entries = ReadArray(*ids, property);
                    for (std::size_t index = 0; index < entries.size(); ++index)
                        destination.push_back(ReadUnsigned(entries[index],
                            property + "[" + std::to_string(index) + "]"));
                }
            };
            readIds("hiddenObjectIds", document.hiddenObjectIds);
            readIds("hiddenLightIds", document.hiddenLightIds);
        }

        if (const auto error = ValidateSceneDocument(document))
        {
            ReadError(error->property, error->message);
        }

        return document;
    }
}