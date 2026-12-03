#include <ForgeSim/Renderer/AdaptiveGrid.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/ext/matrix_clip_space.hpp>
#include <cmath>
#include <iostream>
#include <limits>
#include <set>
#include <stdexcept>

using namespace ForgeSim::Renderer;
namespace
{
    void Require(bool condition, const char* message)
    { if (!condition) throw std::runtime_error(message); }
    bool Close(double a, double b) { return std::abs(a-b) <= 1e-9 * std::max(1.0,std::abs(b)); }
    auto Layout(glm::vec3 camera, std::optional<AdaptiveGridLayout> previous = std::nullopt)
    { return CalculateAdaptiveGridLayout(camera,{0,-1,0},2.414213562,2,600,previous); }

    void TestScaleSelection()
    {
        for (const float altitude : {.001f,.01f,.1f,1.0f,10.0f,100.0f,1000.0f})
        {
            const auto grid = Layout({0,altitude,0});
            Require(grid.has_value(),"Ordinary finite camera must produce a grid");
            Require(std::abs(std::log10(grid->spacing)-std::round(std::log10(grid->spacing)))<1e-10,
                "Minor spacing must use powers of ten");
            Require(Close(grid->spacing,static_cast<double>(altitude)*.01),
                "Grid must scale across tiny parts, ordinary props and architecture");
            const auto negative = Layout({0,-altitude,0});
            Require(negative->spacing == grid->spacing,"Below-ground camera needs equivalent spacing");
        }
        const auto previous = Layout({0,1,0});
        Require(Layout({0,1.1f,0},previous)->spacing == previous->spacing,
            "Small camera changes must retain the spacing tier");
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
        Require(near->SameGeometry(*first),"Movement within the snapped region must reuse the same geometry");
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

    void TestContinuousLevels()
    {
        const double boundary = .1 * 600 * 2.414213562 / 48;
        const auto before = Layout({0,static_cast<float>(boundary*.9999),0});
        const auto after = Layout({0,static_cast<float>(boundary*1.0001),0});
        Require(Close(after->spacing,before->spacing*10),"Boundary test must cross a full decade");
        const auto w0=CalculateAdaptiveGridWeights(before->transition);
        const auto w1=CalculateAdaptiveGridWeights(after->transition);
        Require(w0.minor<.0001f && std::abs(w0.major-w1.minor)<.0001f &&
            std::abs(w0.coarse-w1.major)<.0001f,
            "Shared physical lines must keep opacity across decade changes");
        const auto stationary=Layout({0,1,0});
        const auto smallMove=Layout({0,1.0001f,0},stationary);
        Require(stationary->SameGeometry(*smallMove) && stationary->transition!=smallMove->transition,
            "Continuous opacity updates must not force geometry uploads");
        for (const auto position : {glm::vec3{0,1,0},glm::vec3{2,1,-3}})
        {
            const auto layout=*Layout(position);
            std::set<std::pair<int,long long>> keys;
            std::size_t count=0;
            for (const auto layer : {GridLineLayer::Minor,GridLineLayer::Major,GridLineLayer::Coarse,GridLineLayer::Axes})
            {
                const auto lines=CreateAdaptiveGridLines(layout,layer); count+=lines.size();
                for (std::size_t i=0;i<lines.size();i+=2)
                {
                    const bool horizontal=lines[i].position.z==lines[i+1].position.z;
                    const double offset=horizontal?lines[i].position.z:lines[i].position.x;
                    const auto key=std::pair{horizontal?0:1, std::llround(offset/layout.spacing)};
                    Require(keys.insert(key).second,"Overlapping grid levels must not double-blend shared lines");
                }
            }
            Require(count==CreateAdaptiveGridLines(layout).size(),"Layer partition must retain every grid line exactly once");
        }
    }

    void TestGridDepthRange()
    {
        const auto projection = glm::perspective(glm::radians(45.0f),2.0f,.1f,1000.0f);
        const auto original = projection;
        for (const float altitude : {.00001f,.001f,.01f})
        {
            const glm::vec3 camera{0,altitude,0};
            const auto layout=*Layout(camera);
            const auto gridProjection=CreateAdaptiveGridProjection(layout,projection,camera);
            const auto sceneClip=projection*glm::vec4{0,0,-altitude,1};
            const auto gridClip=gridProjection*glm::vec4{0,0,-altitude,1};
            Require(sceneClip.z < -sceneClip.w && gridClip.z >= -gridClip.w && gridClip.z <= gridClip.w,
                "Grid near range must retain the ground when the scene camera clips it");
            Require(gridProjection[0]==projection[0] && gridProjection[1]==projection[1],
                "Grid clipping changes must preserve XY projection and alignment");
        }
        const auto shortProjection=glm::perspective(glm::radians(45.0f),2.0f,.1f,.5f);
        const auto layout=*Layout({0,1,0});
        const auto extended=CreateAdaptiveGridProjection(layout,shortProjection,{0,1,0});
        const auto clip=extended*glm::vec4{0,0,-1,1};
        Require(clip.z<=clip.w && clip.z>=-clip.w,"Grid far range must be independent of a short model camera");
        Require(projection==original,"Grid clipping must never mutate the scene projection");
        const auto startup=CalculateAdaptiveGridLayout({6,4,6},glm::normalize(glm::vec3{-6,-4,-6}),2.414213562,3,428);
        Require(startup && startup->fadeDistance>30 && startup->halfLineCount<=2048,
            "Startup grid must reach farther without increasing the existing vertex cap");
        const auto budget=CreateAdaptiveGridLines(*startup).size();
        Require(budget<=16388,"Extended coverage must retain the bounded vertex budget");
        std::cout<<"Startup grid: fade radius="<<startup->fadeDistance<<" m; vertices="<<budget<<" (cap 16388)\n";
    }

    void TestContinuousNavigationScale()
    {
        const auto fine=Layout({0,1e-9f,0});
        const auto plane=Layout({0,0,0});
        Require(fine && plane && fine->spacing==1e-6 && fine->navigationScale>0 &&
            fine->navigationScale<1e-6 && plane->navigationScale==0,
            "Navigation scale must continue below the minimum visible grid tier");
        const auto first=Layout({0,.01f,0});
        const auto second=Layout({0,.010001f,0},first);
        Require(second->navigationScale>first->navigationScale && first->SameGeometry(*second),
            "Continuous navigation-scale updates must not force grid geometry uploads");
    }

    void TestSubCellViewStability()
    {
        const glm::dvec3 start{4.58496,2e-6,-10.7217};
        const glm::vec3 direction{0,-1,0};
        const auto first=*CalculateAdaptiveGridLayout(start,direction,2.4,2,600);
        const auto rotation=glm::lookAt(glm::vec3{0,1,0},glm::vec3{0},glm::vec3{0,0,-1});
        const auto initialView=CreateAdaptiveGridView(first,rotation,start);
        std::optional<AdaptiveGridLayout> previous=first;
        for (int step=1;step<=100;++step)
        {
            const glm::dvec3 camera=start+glm::dvec3{step*1e-10,-step*1e-10,0};
            const auto current=*CalculateAdaptiveGridLayout(camera,direction,2.4,2,600,previous);
            Require(first.SameGeometry(current),"Slow sub-cell descent should not regenerate a stable grid region");
            const auto v=CreateAdaptiveGridView(current,rotation,camera);
            const auto expected=glm::dmat3{rotation}*(start-camera);
            const auto actual=glm::dvec3{v[3]-initialView[3]};
            Require(glm::length(actual-expected)<1e-12,
                "Grid view must follow continuous sub-cell camera movement at a distant world anchor");
            previous=current;
        }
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
    try { TestScaleSelection();TestSnappingAndAxes();TestProjectionAndPrecision();TestContinuousLevels();TestGridDepthRange();TestContinuousNavigationScale();TestSubCellViewStability();TestInvalidViews(); }
    catch(const std::exception& error) { std::cerr<<error.what()<<'\n';return 1; }
    std::cout<<"Adaptive grid spacing, snapping, axes, precision and invalid-view tests passed\n";
}
