#include "ModelNodeQuery.hpp"
#include "SceneBounds.hpp"

#include <ForgeSim/Assets/GltfLoader.hpp>
#include <array>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>

namespace
{
    using namespace ForgeSim;
    using namespace ForgeSim::Sandbox;
    void Require(bool condition, const char* message)
    { if (!condition) throw std::runtime_error(message); }
    bool Near(const glm::dvec3& actual, const glm::dvec3& expected, double tolerance = 1e-5)
    { return glm::length(actual - expected) < tolerance; }

    void TestImportedDimensions()
    {
        auto asset = Assets::LoadGltfScene(std::filesystem::path{FORGESIM_TEST_ASSET_DIRECTORY} / "WorldScale.gltf");
        const ModelNodeQuery query{asset};
        const auto meter = query.WorldBounds(4, glm::mat4{1});
        const auto tiny = query.WorldBounds(3, glm::mat4{1});
        const auto matrix = query.WorldBounds(2, glm::mat4{1});
        const auto child = query.WorldBounds(1, glm::mat4{1});
        Require(meter && Near(BoundsDimensionsMeters(*meter), {1,1,1}), "One-meter cube changed during import.");
        Require(tiny && Near(BoundsDimensionsMeters(*tiny), {.001,.001,.001}, 1e-9),
            "Millimeter geometry was enlarged or lost during import.");
        Require(matrix && Near(BoundsDimensionsMeters(*matrix), {.5,.25,2}) &&
            Near(matrix->minimum, {-10.25,-.125,-1}), "Authored matrix scale/translation changed.");
        Require(child && Near(child->minimum, {11,4.5,10}) && Near(child->maximum, {13,7.5,14}),
            "Nested translation and nonuniform node scale were not composed once.");
        Require(std::abs(asset.meshes[0].primitives[0].geometry.vertices[0].position[0] + .5f) < 1e-7f,
            "Mesh-local vertex coordinates were normalized or baked during import.");

        // Isolate the scaled hierarchy as an independent imported model instance.
        asset.rootNodeIndices = {0};
        const ModelNodeQuery single{asset};
        const auto model = single.ModelBounds();
        Require(model.has_value(), "Known-size model has no bounds.");
        SandboxObject object{};
        object.localBounds = model;
        object.transform.position = {100,5,-4};
        object.transform.scale = {-2,1,.5f};
        object.transform.rotationRadians.z = std::numbers::pi_v<float> * .5f;
        const auto world = CalculateSceneBounds(std::span<const SandboxObject>{&object,1}, *model);
        Require(Near(world.minimum, {92.5,-21,1}) && Near(world.maximum, {95.5,-17,3}) &&
            Near(BoundsDimensionsMeters(world), {3,4,2}), "Instance rotation, signed scale or translation changed dimensions.");
        const auto nodeWorld = single.WorldBounds(1, object.transform.ModelMatrix());
        Require(nodeWorld && Near(nodeWorld->minimum, world.minimum) && Near(nodeWorld->maximum, world.maximum),
            "Object bounds and node bounds disagree about world units.");
        const auto hit = single.Pick(asset, {{94,-19,10},{0,0,-1}}, object.transform.ModelMatrix());
        Require(hit && hit->nodeIndex == 1 && std::abs(hit->distance - 7) < 1e-4f,
            "Geometry picking does not use the same transformed meter coordinates.");
        const auto sourceBefore = object.localBounds;
        Require(object.transform.TrySetPivot({12,6,12}), "Valid pivot change failed.");
        const auto repivoted = CalculateSceneBounds(std::span<const SandboxObject>{&object,1}, *model);
        Require(Near(repivoted.minimum, world.minimum) && Near(repivoted.maximum, world.maximum) &&
            Near(object.localBounds->minimum, sourceBefore->minimum), "Changing pivot moved or rescaled geometry.");
    }

    void TestDiagnosticExtents()
    {
        using Renderer::AxisAlignedBoundingBox;
        const float largest = std::numeric_limits<float>::max();
        Require(std::isfinite(BoundsDimensionsMeters({{-largest,0,0},{largest,0,0}}).x),
            "Finite wide bounds overflowed diagnostic subtraction.");
        Require(Near(BoundsDimensionsMeters({{2,3,4},{2,3,4}}), {0,0,0}), "Point bounds have nonzero dimensions.");
        for (const auto& bounds : std::array<AxisAlignedBoundingBox,3>{
            AxisAlignedBoundingBox{{1,0,0},{0,1,1}},
            AxisAlignedBoundingBox{{0,0,0},{std::numeric_limits<float>::infinity(),1,1}},
            AxisAlignedBoundingBox{{std::numeric_limits<float>::quiet_NaN(),0,0},{1,1,1}}})
        {
            bool rejected = false;
            try { static_cast<void>(BoundsDimensionsMeters(bounds)); }
            catch (const std::invalid_argument&) { rejected = true; }
            Require(rejected, "Invalid diagnostic bounds were accepted.");
        }
    }
}
int main()
{
    try { TestImportedDimensions(); TestDiagnosticExtents(); }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
