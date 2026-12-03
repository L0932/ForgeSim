#include "SceneCameraFraming.hpp"
#include "FocusDistanceNavigation.hpp"
#include "GridPrecisionNavigation.hpp"
#include "SceneCameraValidation.hpp"
#include "SelectionFocusToggle.hpp"
#include <ForgeSim/Renderer/DebugGeometry.hpp>
#include <cmath>
#include <iostream>
#include <glm/trigonometric.hpp>
#include <limits>
#include <stdexcept>

using namespace ForgeSim;
namespace
{
    void Require(bool condition, const char* message)
    {
        if (!condition) throw std::runtime_error(message);
    }
}
int main()
{
    try
    {
        // Test portrait and wide views, thin/deep bounds, shifted origins,
        // small props, large scenes, and a degenerate point asset.
        for (const auto& box : {
            Renderer::AxisAlignedBoundingBox{{-30,-4,-20},{30,4,20}},
            Renderer::AxisAlignedBoundingBox{{-40,-.001f,-10},{40,.001f,10}},
            Renderer::AxisAlignedBoundingBox{{100,20,-50},{101,50,-49}},
            Renderer::AxisAlignedBoundingBox{glm::vec3{-.01f},glm::vec3{.01f}},
            Renderer::AxisAlignedBoundingBox{glm::vec3{-1000},glm::vec3{1000}},
            Renderer::AxisAlignedBoundingBox{{0,0,0},{0,0,0}}})
        {
            for (float aspect : {.5f, 1.6f, 2.4f})
            {
                const auto camera=Sandbox::CreateSceneCameraFraming(box,aspect).camera;
                const auto projectionView=camera.ProjectionMatrix(aspect)*camera.ViewMatrix();
                for (unsigned int corner=0;corner<8;++corner)
                {
                    const glm::vec3 point{corner&1u?box.maximum.x:box.minimum.x,
                        corner&2u?box.maximum.y:box.minimum.y,corner&4u?box.maximum.z:box.minimum.z};
                    const auto clip=projectionView*glm::vec4{point,1};
                    Require(clip.w>0 && std::abs(clip.x/clip.w)<1 && std::abs(clip.y/clip.w)<1 &&
                        clip.z/clip.w>-1 && clip.z/clip.w<1, "Scene framing must contain every bounding-box corner");
                    Require(glm::length(point-camera.Position())<camera.FarClippingPlane(),
                        "Far clipping must retain all corners when rotating in place");
                }
            }
        }
        const Renderer::AxisAlignedBoundingBox shed{{-30,-4,-20},{30,4,20}};
        const auto shedCamera=Sandbox::CreateSceneCameraFraming(shed,2.0f).camera;
        Require(shedCamera.NearClippingPlane()==.1f,
            "Shed-scale automatic framing must not reintroduce a millimetric near plane");
        const float oldRadius=glm::length(shed.maximum-shed.minimum)*.5f;
        const float oldDistance=oldRadius/std::sin(glm::radians(45.0f)*.5f)*1.25f;
        Require(shedCamera.Position().z<oldDistance*.7f,
            "Wide scene framing should fit the box substantially closer than the old sphere fit");
        Require(shedCamera.FarClippingPlane()<oldDistance+oldRadius*4,
            "Automatic far clipping avoids the old excessive range");
        const Renderer::AxisAlignedBoundingBox city{glm::vec3{-1000.0f}, glm::vec3{1000.0f}};
        const Renderer::AxisAlignedBoundingBox prop{glm::vec3{-0.01f}, glm::vec3{0.01f}};
        auto large = Sandbox::CreateSceneCameraFraming(city, 1.6f);
        auto small = Sandbox::CreateSceneCameraFraming(prop, 1.6f);
        Require(large.camera.NearClippingPlane() == 0.1f, "Large-scene near clip remains suitable for close navigation");
        Require(small.camera.NearClippingPlane() < 0.001f, "Small scene has a proportionally smaller near clip");
        Require(large.controller.MovementSpeed() == 10.0f && small.controller.MovementSpeed() == 10.0f &&
            Sandbox::FreeCameraController{}.MovementSpeed() == 10.0f,
            "Default speed must be 10 for every model scale and a fresh controller");
        Require(Sandbox::CreateSceneCameraFraming(city, 0.5f).controller.MovementSpeed() ==
            large.controller.MovementSpeed(), "Viewport aspect does not change navigation speed");
        large.controller.SetMovementSpeed(0.25f);
        const Renderer::AxisAlignedBoundingBox defaultScene{glm::vec3{-1.0f}, glm::vec3{1.0f}};
        auto navigation = Sandbox::CreateSceneCameraController(prop, 0.001f);
        navigation = Sandbox::CreateSceneCameraController(defaultScene);
        Require(navigation.MovementSpeed() ==
            Sandbox::CreateSceneCameraFraming(defaultScene, 1.6f).controller.MovementSpeed(),
            "Opening a scene without a saved speed must discard the previous scene's manual speed");
        navigation = Sandbox::CreateSceneCameraController(city, 2.5f);
        Require(navigation.MovementSpeed() == 2.5f, "Opening a scene must restore its own saved speed");
        navigation = Sandbox::CreateSceneCameraController(prop);
        Require(navigation.MovementSpeed() == small.controller.MovementSpeed(),
            "Returning to a scene without a saved speed must restore the default 10");
        auto workspace = Sandbox::CreateEmptySceneCameraFraming(1.6f);
        Require(workspace.camera.NearClippingPlane() == 0.1f && workspace.camera.FarClippingPlane() == 1000.0f &&
            workspace.controller.MovementSpeed() == 10.0f,
            "Fresh scenes need workspace clipping and default navigation speed");
        Require(workspace.camera.Position().y > 0.0f && workspace.camera.ForwardDirection().y < 0.0f &&
            glm::dot(glm::normalize(-workspace.camera.Position()), workspace.camera.ForwardDirection()) > 0.999f,
            "Workspace camera must look down toward the origin");
        // Simulate replacing the previous scene's camera, including custom clips.
        workspace.camera = Renderer::PerspectiveCamera{{0,0,5}, {0,0,0}, {0,1,0}, 0.9f, 2.0f, 3.0f};
        workspace = Sandbox::CreateEmptySceneCameraFraming(0.5f);
        Require(workspace.camera.NearClippingPlane() == 0.1f && workspace.camera.FarClippingPlane() == 1000.0f,
            "New workspace must not inherit previous near/far values or depend on viewport aspect");
        const Renderer::ReferenceGridSpecification grid;
        const float halfExtent = static_cast<float>(grid.halfLineCount) * grid.spacing;
        for (float x : {-halfExtent, halfExtent})
            for (float z : {-halfExtent, halfExtent})
                Require(glm::length(glm::vec3{x,grid.height,z} - workspace.camera.Position()) <
                    workspace.camera.FarClippingPlane(),
                    "The complete reference grid must remain inside far clipping when rotating");
        // Explicit speed suggestion follows selected dimensions, not the full scene.
        Require(std::abs(Sandbox::SuggestedCameraMovementSpeed({{0,0,0},{.001f,.0005f,.0002f}}) - .0005f) < 1e-8f,
            "Millimeter selections need practical precision speed");
        Require(Sandbox::SuggestedCameraMovementSpeed({{0,0,0},{2,6,1}}) == 3.0f,
            "Speed suggestion must use half the longest extent per second");
        Require(Sandbox::SuggestedCameraMovementSpeed({{100,200,300},{102,206,301}}) == 3.0f,
            "Translation must not affect suggested speed");
        Require(Sandbox::SuggestedCameraMovementSpeed({{0,0,0},{0,0,0}}) == Sandbox::MinimumCameraMovementSpeed &&
            Sandbox::SuggestedCameraMovementSpeed({glm::vec3{-std::numeric_limits<float>::max()},
                glm::vec3{std::numeric_limits<float>::max()}}) == 10000.0f,
            "Point and enormous selections must clamp safely without extent overflow");
        for (const auto bounds : {Renderer::AxisAlignedBoundingBox{{1,0,0},{0,1,1}},
            Renderer::AxisAlignedBoundingBox{{0,0,0},{std::numeric_limits<float>::infinity(),1,1}}})
        {
            bool rejected = false;
            try { static_cast<void>(Sandbox::SuggestedCameraMovementSpeed(bounds)); }
            catch (const std::invalid_argument&) { rejected = true; }
            Require(rejected, "Malformed speed-selection bounds must be rejected");
        }
        Require(large.controller.MovementSpeed() == .25f,
            "Computing a speed suggestion must not silently replace manual speed");
        Require(Sandbox::SuggestedLightMovementSpeed({0,0,2},{0,0,0}) == 1.0f &&
            std::abs(Sandbox::SuggestedLightMovementSpeed({0,0,.02f},{0,0,0}) - .01f) < 1e-7f,
            "Light speed must follow distance instead of fixed focus bounds");
        Require(Sandbox::SuggestedLightMovementSpeed({5,2,5},{5,2,3}) == 1.0f &&
            Sandbox::SuggestedLightMovementSpeed({0,0,0},{0,0,0}) == Sandbox::MinimumCameraMovementSpeed &&
            Sandbox::SuggestedLightMovementSpeed(glm::vec3{-std::numeric_limits<float>::max()},
                glm::vec3{std::numeric_limits<float>::max()}) == 10000.0f,
            "Light distance speed must be translation invariant and safely bounded");
        bool invalidLightPosition = false;
        try { static_cast<void>(Sandbox::SuggestedLightMovementSpeed(
            {std::numeric_limits<float>::quiet_NaN(),0,0},{0,0,0})); }
        catch (const std::invalid_argument&) { invalidLightPosition = true; }
        Require(invalidLightPosition, "Invalid light/camera positions must be rejected");
        Sandbox::FocusDistanceNavigation tracking;
        Sandbox::SceneSelection lightSelection; lightSelection.SelectLight(1);
        const Renderer::AxisAlignedBoundingBox anchor{glm::vec3{0},glm::vec3{0}};
        Require(!tracking.EffectiveSpeed(lightSelection,1,{0,0,2},anchor),
            "Tracking must wait for explicit focus");
        tracking.Start(lightSelection,1);
        Require(tracking.EffectiveSpeed(lightSelection,1,{0,0,2},anchor) == 1.0f &&
            tracking.EffectiveSpeed(lightSelection,1,{0,0,1},anchor) == .5f,
            "F-focused lights must slow down on approach");
        Sandbox::SceneSelection other; other.SelectLight(2);
        Require(!tracking.EffectiveSpeed(other,1,{0,0,2},anchor) &&
            !tracking.EffectiveSpeed(lightSelection,1,{0,0,2},anchor),
            "Changing selection stops tracking permanently until F is pressed again");
        tracking.Start(lightSelection,1);
        Require(!tracking.EffectiveSpeed(lightSelection,2,{0,0,2},anchor),
            "Manual speed changes stop tracking");
        tracking.Start(lightSelection,1);
        Require(!tracking.EffectiveSpeed(lightSelection,1,{0,0,2},std::nullopt),
            "Deleting the focused target stops tracking");
        tracking.Start(lightSelection,1); tracking.Reset();
        Require(!tracking.EffectiveSpeed(lightSelection,1,{0,0,2},anchor),
            "Scene reset or restoring the pre-focus view clears tracking");
        Sandbox::SceneSelection objectSelection; objectSelection.SelectObject(42);
        tracking.Start(objectSelection,10);
        const Renderer::AxisAlignedBoundingBox box{{-1,-1,-1},{1,1,1}};
        Require(tracking.EffectiveSpeed(objectSelection,10,{0,0,3},box) == 1.0f &&
            tracking.EffectiveSpeed(objectSelection,10,{0,0,2},box) == .5f,
            "Focused objects must use distance to the surface, not to their center");
        Require(std::abs(*tracking.EffectiveSpeed(objectSelection,10,{0,0,0},box) - .02f) < 1e-7f,
            "Inside bounds must retain a scale-relative navigation floor");
        Sandbox::SceneSelection node; node.SelectNode(42,0,"asset.glb");
        tracking.Start(node,10); node.SelectNode(42,1,"asset.glb");
        Require(!tracking.EffectiveSpeed(node,10,{0,0,3},box), "Changing selected nodes stops tracking");
        Sandbox::SceneSelection multi; multi.AddObject(1); multi.AddObject(2);
        tracking.Start(multi,10); multi.SelectObject(1);
        Require(!tracking.EffectiveSpeed(multi,10,{0,0,3},box), "Changing a multi-selection stops tracking");
        tracking.Start(objectSelection,10);
        const Renderer::AxisAlignedBoundingBox tiny{{-.001f,-.001f,-.001f},{.001f,.001f,.001f}};
        Require(std::abs(*tracking.EffectiveSpeed(objectSelection,10,{0,0,.003f},tiny)-.001f)<1e-8f,
            "Millimeter objects must retain fine approach speeds");
        Sandbox::FreeCameraController baseController; baseController.SetMovementSpeed(1);
        tracking.Start(lightSelection,1);
        Renderer::PerspectiveCamera approach{{0,0,2},{0,0,0},{0,1,0},glm::radians(45.0f),.1f,100};
        Platform::InputState approachInput; approachInput.SetKeyState(Platform::Key::W,true);
        float previousStep = 1;
        for (int step = 0; step < 40; ++step)
        {
            const auto before = approach.Position();
            auto transientController = baseController;
            transientController.SetMovementSpeed(*tracking.EffectiveSpeed(lightSelection,1,before,anchor));
            transientController.Update(approach,approachInput,.1f);
            const float moved = glm::length(approach.Position()-before);
            Require(moved > 0 && moved < previousStep && approach.Position().z > 0,
                "Approach must ease down rather than accelerate or overshoot the target");
            Require(baseController.MovementSpeed() == 1, "Tracking must preserve saved/manual speed");
            previousStep = moved;
        }
        // Regression: base 11 -> focus -> move in/out -> F -> base 11 immediately.
        baseController.SetMovementSpeed(11);
        tracking.Start(objectSelection,baseController.MovementSpeed());
        for (float depth : {3.0f,1.1f,5.0f})
            Require(tracking.EffectiveSpeed(objectSelection,11,{0,0,depth},box).has_value(),
                "Flying must keep adaptation active until the next F press");
        Require(tracking.EndOnFocusPress() &&
            !tracking.EffectiveSpeed(objectSelection,11,{0,0,5},box) &&
            baseController.MovementSpeed()==11,
            "Second F must restore 11 immediately, not begin another adaptive focus");
        Require(!tracking.EndOnFocusPress(), "A later F press may begin a fresh focus");
        tracking.Start(objectSelection,11);
        tracking.SetEnabled(false);
        Require(!tracking.Enabled() && !tracking.EffectiveSpeed(objectSelection,11,{0,0,3},box) &&
            baseController.MovementSpeed()==11,
            "Unchecking adaptation must restore the original base speed");
        tracking.Start(objectSelection,11);
        Require(!tracking.EffectiveSpeed(objectSelection,11,{0,0,3},box),
            "F must leave speed fixed while the preference is off");
        tracking.Reset();
        Require(!tracking.Enabled(), "Scene resets must retain the session preference");
        tracking.SetEnabled(true);
        Require(!tracking.EffectiveSpeed(objectSelection,11,{0,0,3},box),
            "Rechecking must wait for a new F press");
        tracking.Start(objectSelection,11);
        Require(tracking.EffectiveSpeed(objectSelection,11,{0,0,3},box).has_value(),
            "F must activate adaptation again after re-enabling the preference");
        Sandbox::GridPrecisionNavigation gridPrecision;
        Require(gridPrecision.Enabled() && gridPrecision.EffectiveSpeed(11,.001,true).has_value(),
            "Grid speed must be enabled by default for a visible grid");
        Require(!gridPrecision.EffectiveSpeed(11,.001,false),
            "Default grid speed must not affect a hidden grid");
        gridPrecision.SetEnabled(false);
        Require(!gridPrecision.EffectiveSpeed(11,.001,false) && !gridPrecision.EffectiveSpeed(11,.001,true),
            "Hiding/showing the grid must not override the user's off choice");
        gridPrecision.SetEnabled(true);
        Require(std::abs(*gridPrecision.EffectiveSpeed(11,.001,true)-.002f)<1e-7f,
            "Millimeter navigation should favor precise work");
        Require(std::abs(*gridPrecision.EffectiveSpeed(11,.01,true)-.03f)<1e-7f &&
            std::abs(*gridPrecision.EffectiveSpeed(11,1e-5,true)-.00001f)<1e-10f &&
            std::abs(*gridPrecision.EffectiveSpeed(11,1e-6,true)-.0000005f)<1e-12f,
            "Continuous precision curve must pass through its useful scale guide points");
        Require(*gridPrecision.EffectiveSpeed(11,.1,true)==11 &&
            *gridPrecision.EffectiveSpeed(11,1,true)==11,
            "Ordinary grid views must retain the normal camera speed");
        float previousSpeed=0;
        for (int step=0;step<=1200;++step)
        {
            const double scale=std::pow(10.0,-9.0+static_cast<double>(step)*8/1200);
            const float speed=*gridPrecision.EffectiveSpeed(11,scale,true);
            Require(speed>=previousSpeed && speed<=11,
                "Speed curve must be monotone, bounded and continuous across grid tiers");
            if (previousSpeed>0) Require(speed/previousSpeed<1.1f,
                "A small scale change must not abruptly switch speed");
            previousSpeed=speed;
        }
        Require(*gridPrecision.EffectiveSpeed(.001f,.01,true)==.001f,
            "Grid precision must never increase a slower manual speed");
        Require(*gridPrecision.EffectiveSpeed(11,1e-7,true)<.00001f,
            "Below minimum grid resolution, navigation must still ease down");
        Require(*gridPrecision.EffectiveSpeed(11,.00001f,true) < *gridPrecision.EffectiveSpeed(11,.001f,true),
            "Grid precision must slow continuously on approach");
        Require(!gridPrecision.EffectiveSpeed(11,.001f,false),"Hidden grids must not alter navigation");
        Require(*gridPrecision.EffectiveSpeed(11,0,true)==Sandbox::MinimumCameraMovementSpeed,
            "Grid precision must remain bounded at the plane");
        Sandbox::FreeCameraController micro;
        micro.SetMovementSpeed(Sandbox::MinimumCameraMovementSpeed);
        Require(!Sandbox::ValidateCameraMovementSpeed(micro.MovementSpeed()),
            "Scene persistence validation must accept the same lower speed as navigation");
        Require(!Sandbox::CreateSceneCameraController(prop,micro.MovementSpeed()).AdjustMovementSpeed(-1),
            "Wheel adjustment must safely clamp at the new minimum");
        Renderer::PerspectiveCamera accumulated{{7,0,8},{7,0,7},{0,1,0},.8f,.1f,100};
        const auto startPosition=accumulated.Position();
        Sandbox::SelectionFocusToggle precisionFocus;
        for(int step=0;step<200;++step)
        {
            accumulated=precisionFocus.EndForNavigation(accumulated);
            accumulated.Translate({1e-8f,0,0});
        }
        Require(accumulated.Position().x>startPosition.x &&
            std::abs((accumulated.Position().x-startPosition.x)-2e-6f)<5e-7f,
            "Sub-float translation must accumulate instead of getting discarded every frame");
        Require(glm::dot(accumulated.ForwardDirection(),glm::vec3{0,0,-1})>.999f,
            "Accumulated translation must preserve camera orientation");
        Renderer::PerspectiveCamera preciseCamera{{4.58496f,2e-6f,-10.7217f},
            {4.58496f,2e-6f,-11.7217f},{0,1,0},.8f,.1f,100};
        const auto preciseStart=preciseCamera.PrecisePosition();
        const auto roundedStart=preciseCamera.Position();
        preciseCamera.Translate({1e-8f,0,0});
        Require(preciseCamera.Position()==roundedStart &&
            std::abs((preciseCamera.PrecisePosition().x-preciseStart.x)-1e-8)<1e-12,
            "Precise camera position must retain movement smaller than a float world-position step");
        const auto forwardBefore=preciseCamera.ForwardDirection();
        for(int step=0;step<1000;++step) preciseCamera.Rotate(0,0);
        Require(preciseCamera.ForwardDirection()==forwardBefore,
            "Zero mouse motion must not repeatedly quantize the view orientation");
        Platform::InputState input;
        input.SetKeyState(Platform::Key::W, true);
        auto normal = large.camera;
        auto slow = large.camera;
        large.controller.Update(normal, input, 0.1f);
        input.SetKeyState(Platform::Key::LeftControl, true);
        large.controller.Update(slow, input, 0.1f);
        const float normalDistance = glm::length(normal.Position() - large.camera.Position());
        const float slowDistance = glm::length(slow.Position() - large.camera.Position());
        // Large initial coordinates quantize tiny displacements in float space.
        Require(normalDistance > 0.0f && slowDistance > 0.0f && slowDistance < normalDistance * 0.2f,
            "Ctrl provides substantially slower precision movement");
        Require(large.controller.MovementSpeed() == 0.25f, "Slow modifier does not alter base speed");
        for (float invalid : {0.0f, -1.0f, std::numeric_limits<float>::infinity(),
            std::numeric_limits<float>::quiet_NaN(), 10001.0f})
        {
            bool failed = false;
            try { large.controller.SetMovementSpeed(invalid); }
            catch (const std::invalid_argument&) { failed = true; }
            Require(failed && large.controller.MovementSpeed() == 0.25f,
                "Invalid manual speed is rejected without changing the setting");
        }
        std::cout << "Scale-aware framing, manual speed, and precision navigation passed\n";
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
