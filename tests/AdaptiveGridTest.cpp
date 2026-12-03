#include <ForgeSim/Renderer/AdaptiveGrid.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace ForgeSim::Renderer;
namespace
{
    void Require(bool condition, const char* message)
    { if (!condition) throw std::runtime_error(message); }
    bool Close(double a, double b) { return std::abs(a-b) <= 1e-9 * std::max(1.0,std::abs(b)); }
    auto Layout(glm::vec3 camera, std::optional<AdaptiveGridLayout> previous = std::nullopt)
    { return CalculateAdaptiveGridLayout(camera,{0,-1,0},2.414213562,2,600,previous); }

    void TestScaleAndHysteresis()
    {
        for (const float altitude : {.001f,.01f,.1f,1.0f,10.0f,100.0f,1000.0f})
        {
            const auto grid = Layout({0,altitude,0});
            Require(grid.has_value(),"Ordinary finite camera must produce a grid");
            Require(std::abs(std::log10(grid->spacing)-std::round(std::log10(grid->spacing)))<1e-10,
                "Minor spacing must use powers of ten");
            Require(Close(grid->spacing,static_cast<double>(altitude)*.1),
                "Grid must scale across tiny parts, ordinary props and architecture");
            const auto negative = Layout({0,-altitude,0});
            Require(negative->spacing == grid->spacing,"Below-ground camera needs equivalent spacing");
        }
        const auto previous = Layout({0,1,0});
        Require(Layout({0,1.1f,0},previous)->spacing == previous->spacing,
            "Small camera changes must retain the spacing tier");
        // Nearest-tier transition is around 0.95m for these projection settings.
        const auto stable = Layout({0,.94f,0});
        Require(Layout({0,.96f,0},stable)->spacing == stable->spacing,
            "Near-boundary movement must not flicker tiers");
        Require(Layout({0,100,0},previous)->spacing > previous->spacing,
            "Moving substantially away must increase spacing");
        Require(Layout({0,.001f,0},previous)->spacing < previous->spacing,
            "Close inspection must decrease spacing");
    }

    void TestSnappingAndAxes()
    {
        const auto first = Layout({0,1,0});
        const float spacing = static_cast<float>(first->spacing);
        const auto near = Layout({spacing,1,spacing},first);
        Require(*near == *first,"Movement within the snapped region must reuse the same geometry");
        const auto shifted = Layout({spacing*20,1,-spacing*20},first);
        Require(shifted->centerLineX == 20 && shifted->centerLineZ == -20,
            "Grid must follow positive and negative world positions on major intervals");
        const auto stable = Layout({spacing*24.9f,1,-spacing*20},shifted);
        Require(stable->centerLineX == shifted->centerLineX,"Snapping must resist boundary jitter");
        const auto lines = CreateAdaptiveGridLines(*shifted);
        bool xAxisFound=false,zAxisFound=false,majorFound=false,minorFound=false;
        const glm::vec3 xAxis{.9f,.2f,.2f}, zAxis{.2f,.4f,.9f};
        const glm::vec3 major{.42f,.45f,.50f}, minor{.22f,.24f,.27f};
        for (const auto& vertex : lines)
        {
            Require(vertex.position.y==0,"Grid belongs on the world Y=0 plane");
            if (vertex.color==xAxis)
            {
                xAxisFound=true;
                Require(std::abs(vertex.position.z+static_cast<float>(shifted->centerLineZ)*spacing)<1e-6f,
                    "X axis must remain at world Z=0 after recentering");
            }
            if (vertex.color==zAxis)
            {
                zAxisFound=true;
                Require(std::abs(vertex.position.x+static_cast<float>(shifted->centerLineX)*spacing)<1e-6f,
                    "Z axis must remain at world X=0 after recentering");
            }
            majorFound |= vertex.color==major; minorFound |= vertex.color==minor;
        }
        Require(xAxisFound&&zAxisFound&&majorFound&&minorFound,"Axes and both line tiers must be distinguishable");
        const auto far = Layout({10000,1,10000});
        for (const auto& vertex : CreateAdaptiveGridLines(*far))
            Require(vertex.color!=xAxis && vertex.color!=zAxis,
                "Recentered patch must not invent colored axes away from the world origin");
    }

    void TestProjectionAndPrecision()
    {
        const auto ordinary = Layout({3,5,6});
        for (const double aspect : {.25,1.0,4.0})
        {
            const auto grid = CalculateAdaptiveGridLayout({3,5,6},{0,-1,0},2.4,aspect,600);
            Require(grid && grid->halfLineCount<=2048,"Portrait/wide view must stay bounded");
            const auto vertices=CreateAdaptiveGridLines(*grid);
            Require(vertices.size()==static_cast<std::size_t>(grid->halfLineCount*2+1)*4,
                "Line count must match bounded layout");
        }
        Require(CalculateAdaptiveGridLayout({0,1,0},{1,0,0},2.4,2,600).has_value(),
            "Horizon views must remain finite");
        Require(CalculateAdaptiveGridLayout({0,0,0},{0,1,0},2.4,2,600).has_value(),
            "A camera on the ground plane must remain safe");
        const auto biggerFov = CalculateAdaptiveGridLayout({3,5,6},{0,-1,0},.5,2,600);
        Require(biggerFov->spacing >= ordinary->spacing,"Wider FOV must not make minor spacing smaller");
        const glm::vec3 camera{100000,1,100000};
        const auto grid = Layout(camera);
        const auto view = glm::lookAt(camera,camera+glm::vec3{0,-1,0},glm::vec3{0,0,-1});
        const auto localView = CreateAdaptiveGridView(*grid,view,camera);
        const auto eye = localView*glm::vec4{0,0,0,1};
        Require(glm::length(glm::vec3{eye}-glm::vec3{0,0,-1})<1e-6f,
            "Camera-relative anchor must remain precise at large world coordinates");
        const auto lines=CreateAdaptiveGridLines(*grid);
        Require(glm::length(lines[4].position-lines[0].position)>0,
            "Small local spacing must not collapse at a distant world anchor");
        const auto samePhysicalView = CalculateAdaptiveGridLayout({3,5,6},{0,-1,0},2.414213562,2,600);
        Require(samePhysicalView==ordinary,"Framebuffer DPI must not participate in logical-view calculations");
    }

    void TestInvalidViews()
    {
        const auto nan=std::numeric_limits<float>::quiet_NaN();
        Require(!Layout({nan,0,0}) && !Layout({1e30f,1,1e30f}),"Invalid/out-of-range positions must skip safely");
        Require(!CalculateAdaptiveGridLayout({0,1,0},{0,0,0},2.4,2,600),"Zero forward vector must be rejected");
        for (double value : {0.0,-1.0,std::numeric_limits<double>::infinity()})
        {
            Require(!CalculateAdaptiveGridLayout({0,1,0},{0,-1,0},value,2,600),"Invalid projection must be rejected");
            Require(!CalculateAdaptiveGridLayout({0,1,0},{0,-1,0},2.4,value,600),"Invalid aspect must be rejected");
            Require(!CalculateAdaptiveGridLayout({0,1,0},{0,-1,0},2.4,2,value),"Minimized/invalid viewport must skip safely");
        }
        for (const auto bad : {AdaptiveGridLayout{0,0,0,40},AdaptiveGridLayout{1,0,0,3000}})
        {
            bool rejected=false;
            try { static_cast<void>(CreateAdaptiveGridLines(bad)); }
            catch (const std::invalid_argument&) { rejected=true; }
            Require(rejected,"Malformed layouts must fail before allocation");
        }
    }
}
int main()
{
    try { TestScaleAndHysteresis();TestSnappingAndAxes();TestProjectionAndPrecision();TestInvalidViews(); }
    catch(const std::exception& error) { std::cerr<<error.what()<<'\n';return 1; }
    std::cout<<"Adaptive grid spacing, snapping, axes, precision and invalid-view tests passed\n";
}
