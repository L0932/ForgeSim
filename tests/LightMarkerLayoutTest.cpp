#include "LightDebugLayout.hpp"
#include "LightPicking.hpp"
#include <ForgeSim/Renderer/DebugGeometry.hpp>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace ForgeSim;
using namespace ForgeSim::Sandbox;
namespace
{
    void Require(bool condition, const char* message)
    { if (!condition) throw std::runtime_error(message); }

    void TestProjectedSizeAndPicking()
    {
        for (const float depth : {.001f, 1.0f, 10000.0f})
        for (const float fov : {25.0f, 45.0f, 90.0f})
        for (const int height : {400, 1000})
        for (const int dpi : {1, 2})
        {
            const int width = height * 2;
            const auto projection = glm::perspective(glm::radians(fov), 2.0f, depth * .01f, depth * 100.0f);
            const glm::vec3 position{0,0,-depth};
            const auto layout = CalculateLightMarkerLayout(position, glm::mat4{1}, projection, static_cast<float>(height));
            Require(layout.has_value(), "Valid visible marker has no layout.");
            const auto projected = projection * glm::vec4{layout->markerSize,0,-depth,1};
            const float radiusPixels = projected.x / projected.w * static_cast<float>(width) * .5f;
            Require(std::abs(radiusPixels - 12.0f) < .001f, "Marker radius changed with depth, FOV or viewport size.");
            Require(layout->pickRadius == layout->markerSize &&
                std::abs(layout->directionalLength / layout->markerSize - 8) < .0001f,
                "Display/picking policy or directional guide proportions disagree.");
            const std::array<LightPickTarget,1> targets{{{1,{position,layout->pickRadius}}}};
            for (const int offset : {0, 9, 18})
            {
                const auto ray = Renderer::CreateViewportRay((width * .5 + offset) * dpi, height * .5 * dpi,
                    width * dpi, height * dpi, glm::mat4{1}, projection);
                const auto hit = PickClosestLight(ray, targets);
                Require(hit.has_value() == (offset < 12), "Picking does not match the displayed marker at this depth/DPI.");
            }
            const auto vertices = Renderer::CreateDirectionalLightLines({
                .origin=position, .direction={0,0,-1}, .length=layout->directionalLength,
                .color={1,1,1}, .showArrowheads=false, .markerSize=layout->markerSize});
            Require(vertices.size() >= 6, "Directional guide omitted the origin cross.");
            const auto endpoint = vertices[vertices.size()-6].position;
            Require(std::abs(glm::length(endpoint-position) / layout->pickRadius - 1) < .001f,
                "Generated marker geometry exceeds or falls short of its picking radius.");
        }
    }

    void TestRotatedView()
    {
        const auto view = glm::lookAt(glm::vec3{3,4,5}, glm::vec3{0}, glm::vec3{0,1,0});
        const auto inverse = glm::inverse(view);
        const auto projection = glm::perspective(glm::radians(60.0f), 2.0f, .1f, 100.0f);
        const glm::vec3 position{inverse * glm::vec4{2,1,-10,1}};
        const auto layout = CalculateLightMarkerLayout(position, view, projection, 600);
        Require(layout.has_value(), "Rotated/off-axis marker was rejected.");
        const glm::vec3 right{inverse[0]};
        const auto center = projection * view * glm::vec4{position,1};
        const auto edge = projection * view * glm::vec4{position + right * layout->markerSize,1};
        Require(std::abs((edge.x / edge.w - center.x / center.w) * 600 - 12) < .001f,
            "Marker scaling used world distance instead of camera depth.");
    }

    void TestCloseUpPrecision()
    {
        const glm::vec3 anchor{5.77804f,4.33025f,-.267389f};
        const auto projection = glm::perspective(glm::radians(45.0f),2.0f,.1f,1000.0f);
        for (const float distance : {.01f,.0001f,.00001f,.000001f})
        {
            const glm::vec3 camera = anchor + glm::vec3{0,0,distance};
            // Rotation is identity; deliberately avoid world-space lookAt cancellation.
            const auto view = glm::translate(glm::mat4{1},-camera);
            const auto localView = LightMarkerView(anchor,view,camera);
            const auto layout = CalculateLightMarkerLayout(anchor,view,projection,600,camera);
            Require(layout.has_value(),"Near-anchor layout was lost to cancellation");
            const auto vertices = Renderer::CreateDirectionalLightLines({
                .origin=glm::vec3{0},.direction={0,-1,0},.length=layout->directionalLength,
                .color={1,1,1},.showArrowheads=false,.markerSize=layout->markerSize});
            const auto clip = projection * localView * glm::vec4{layout->markerSize,0,0,1};
            Require(std::abs(clip.x/clip.w*600-12)<.001f,
                "Close-up marker must keep its pixel radius at a nonzero world anchor");
            for (std::size_t i=0;i<vertices.size();i+=2)
                Require(glm::length(vertices[i].position-vertices[i+1].position)>0,
                    "Local gizmo line collapsed while approaching its world anchor");
        }
    }

    void TestInvalidAndClippedOrigins()
    {
        const auto projection = glm::perspective(glm::radians(45.0f), 1.0f, .1f, 100.0f);
        for (const auto position : {glm::vec3{0,0,1}, glm::vec3{0,0,0},
            glm::vec3{0,0,-200}, glm::vec3{std::numeric_limits<float>::quiet_NaN(),0,-1}})
            Require(!CalculateLightMarkerLayout(position, glm::mat4{1}, projection, 600),
                "Clipped or invalid origin produced a visible/pickable marker.");
        // The scene near plane must not suppress close editor markers or their picks.
        for (const float depth : {.05f, .001f})
        {
            const auto layout = CalculateLightMarkerLayout({0,0,-depth}, glm::mat4{1}, projection, 600);
            Require(layout.has_value(), "Near clip rejected an editor marker in front of the camera.");
            const std::array<LightPickTarget,1> target{{{1,{{0,0,-depth},layout->pickRadius}}}};
            const auto ray = Renderer::CreateViewportRay(300,300,600,600,glm::mat4{1},projection);
            Require(PickClosestLight(ray,target).has_value(), "Marker inside scene near clip is not pickable.");
        }
        const auto shortView = CalculateLightMarkerLayout({0,0,-1}, glm::mat4{1}, projection, 24);
        Require(shortView && shortView->directionalLength <= .50001f,
            "Short viewport can stretch the guide through the camera plane.");
        for (const float height : {0.0f, -1.0f, std::numeric_limits<float>::infinity()})
            Require(!CalculateLightMarkerLayout({0,0,-1}, glm::mat4{1}, projection, height),
                "Invalid viewport produced a marker.");
        Require(!CalculateLightMarkerLayout({0,0,-1}, glm::mat4{1}, glm::mat4{0}, 600),
            "Degenerate projection produced a marker.");
    }
}
int main()
{
    try { TestProjectedSizeAndPicking(); TestRotatedView(); TestCloseUpPrecision(); TestInvalidAndClippedOrigins(); }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
