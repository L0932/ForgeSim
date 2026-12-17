#include "SceneViewportPanel.hpp"
#include <imgui_internal.h>
#include <iostream>
#include <stdexcept>
using namespace ForgeSim::Sandbox;
void Require(bool value,const char* text){if(!value)throw std::runtime_error(text);}
int main()
{
    ImGui::CreateContext();auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.ConfigFlags|=ImGuiConfigFlags_DockingEnable;
    io.DisplaySize={1280,720};io.DeltaTime=1.f/60;
    unsigned char* pixels;int width,height;io.Fonts->GetTexDataAsRGBA32(&pixels,&width,&height);
    SceneViewportPanel panel;ImGuiID dock=0;SceneViewportState state;bool blocked=false;
    const auto frame=[&]
    {
        ImGui::NewFrame();
        if(!dock)
        {
            dock=ImGui::GetID("ScreenshotTestDock");ImGui::DockBuilderAddNode(dock,ImGuiDockNodeFlags_DockSpace);
            ImGui::DockBuilderSetNodeSize(dock,{1280,720});ImGui::DockBuilderSetNodePos(dock,{0,0});
            ImGuiID left=0,right=0;ImGui::DockBuilderSplitNode(dock,ImGuiDir_Left,.6f,&left,&right);
            ImGui::DockBuilderDockWindow("Scene",left);ImGui::DockBuilderDockWindow("Inspector",right);ImGui::DockBuilderFinish(dock);
        }
        if (!panel.PresentationMode() && ImGui::BeginMainMenuBar())
        {
            ImGui::TextUnformatted("Editor menu");
            ImGui::EndMainMenuBar();
        }
        ImGui::DockSpaceOverViewport(dock,ImGui::GetMainViewport());
        if(blocked)io.WantTextInput=true;
        state=panel.Begin({1,1});panel.End();
        ImGui::Begin("Inspector");ImGui::TextUnformatted("Placeholder inspector");ImGui::End();ImGui::Render();
    };
    try
    {
        frame();frame();frame();
        const auto normal=state.framebufferExtent;const auto originalDock=ImGui::FindWindowByName("Scene")->DockId;
        Require(originalDock!=0,"Scene should start docked");
        panel.SetMaximized(true);frame();frame();
        Require(state.framebufferExtent.width>normal.width && panel.Maximized(),"Maximized viewport must use the workspace width");
        Require(ImGui::FindWindowByName("Scene")->DockId==originalDock,"Maximize must preserve the docked window's DockId");
        panel.SetMaximized(false);frame();frame();
        Require(state.framebufferExtent.width==normal.width && ImGui::FindWindowByName("Scene")->DockId==originalDock,
            "Restore must preserve the prior layout and render extent");
        ImGui::SetWindowFocus("Scene");frame();
        io.AddKeyEvent(ImGuiMod_Shift,true);io.AddKeyEvent(ImGuiKey_Space,true);frame();
        Require(panel.Maximized(),"Shift+Space should maximize a focused Scene");
        io.AddKeyEvent(ImGuiKey_Space,false);io.AddKeyEvent(ImGuiMod_Shift,false);frame();
        io.AddKeyEvent(ImGuiKey_Escape,true);frame();
        Require(!panel.Maximized(),"Escape should restore maximized Scene");
        io.AddKeyEvent(ImGuiKey_Escape,false);frame();
        blocked=true;io.AddKeyEvent(ImGuiMod_Shift,true);io.AddKeyEvent(ImGuiKey_Space,true);frame();
        Require(!panel.Maximized(),"Text input should block viewport maximize shortcut");
        blocked=false;
        io.AddKeyEvent(ImGuiKey_Space,false);io.AddKeyEvent(ImGuiMod_Shift,false);frame();
        ImGui::SetWindowFocus("Scene");frame();
        io.AddKeyEvent(ImGuiMod_Shift,true);io.AddKeyEvent(ImGuiKey_H,true);frame();
        Require(state.toggleSelectionHighlightRequested,"Shift+H should toggle selection overlays");
        frame();
        Require(!state.toggleSelectionHighlightRequested,"Holding H must not repeat the overlay toggle");
        io.AddKeyEvent(ImGuiKey_H,false);io.AddKeyEvent(ImGuiMod_Shift,false);frame();
        io.AddKeyEvent(ImGuiMod_Ctrl,true);io.AddKeyEvent(ImGuiKey_H,true);frame();
        Require(!state.toggleSelectionHighlightRequested,"Ctrl+H must not toggle overlays");
        io.AddKeyEvent(ImGuiKey_H,false);io.AddKeyEvent(ImGuiMod_Ctrl,false);frame();
        ImGui::SetWindowFocus("Inspector");
        io.AddMousePosEvent(state.position.x+state.size.x*.5f,state.position.y+state.size.y*.5f);
        frame();frame();
        Require(state.hovered,"Test cursor should hover over viewport content");
        io.AddKeyEvent(ImGuiMod_Shift,true);io.AddKeyEvent(ImGuiKey_H,true);frame();
        Require(state.toggleSelectionHighlightRequested,"Shift+H should work over Scene with Inspector focused");
        io.AddKeyEvent(ImGuiKey_H,false);frame();
        blocked=true;io.AddKeyEvent(ImGuiKey_H,true);frame();
        Require(!state.toggleSelectionHighlightRequested,"Text input must block hovered overlay shortcuts");
        blocked=false;io.AddKeyEvent(ImGuiKey_H,false);io.AddKeyEvent(ImGuiMod_Shift,false);frame();
        io.AddKeyEvent(ImGuiKey_H,true);frame();
        Require(!state.toggleSelectionHighlightRequested,"Unmodified H must not toggle overlays");
        io.AddKeyEvent(ImGuiKey_H,false);frame();
        io.AddKeyEvent(ImGuiMod_Ctrl,true);io.AddKeyEvent(ImGuiMod_Shift,true);
        io.AddKeyEvent(ImGuiKey_H,true);frame();
        Require(!state.toggleSelectionHighlightRequested,"Ctrl+Shift+H must not trigger Shift+H");
        io.AddKeyEvent(ImGuiKey_H,false);io.AddKeyEvent(ImGuiMod_Ctrl,false);
        io.AddKeyEvent(ImGuiMod_Shift,false);frame();
        ImGui::SetWindowFocus("Inspector");
        io.AddMousePosEvent(state.position.x + state.size.x * .5f, state.position.y + state.size.y * .5f);
        frame();
        frame();
        Require(state.hovered, "Cursor should hover Scene with Inspector focused");
        io.AddKeyEvent(ImGuiMod_Shift, true);
        io.AddKeyEvent(ImGuiKey_Space, true);
        frame();
        Require(panel.Maximized(), "Shift+Space should maximize hovered Scene with Inspector focused");
        io.AddKeyEvent(ImGuiKey_Space, false);
        io.AddKeyEvent(ImGuiMod_Shift, false);
        frame();

        const auto maximizedHeight = state.framebufferExtent.height;
        io.AddKeyEvent(ImGuiKey_F11, true);
        frame();
        Require(panel.PresentationMode(), "F11 should enter Presentation Mode");
        io.AddKeyEvent(ImGuiKey_F11, false);
        frame();
        Require(state.framebufferExtent.width > normal.width, "Presentation Mode should expand Scene");
        Require(state.framebufferExtent.height > maximizedHeight,
            "Presentation Mode should reclaim the main menu bar height");
        io.AddKeyEvent(ImGuiKey_Escape, true);
        frame();
        Require(!panel.PresentationMode() && panel.Maximized(), "Escape should restore the previous maximized view");
        io.AddKeyEvent(ImGuiKey_Escape, false);
        frame();
        panel.SetMaximized(false);
        panel.RequestPresentationToggle();
        frame();
        frame();
        Require(panel.PresentationMode() && state.framebufferExtent.width > normal.width,
            "Presentation Mode should expand a docked Scene");
        Require(ImGui::FindWindowByName("Scene")->DockId == originalDock,
            "Presentation Mode should preserve Scene docking");
        io.AddKeyEvent(ImGuiKey_F11, true);
        frame();
        io.AddKeyEvent(ImGuiKey_F11, false);
        frame();
        Require(!panel.PresentationMode() && state.framebufferExtent.width == normal.width,
            "F11 should return to a docked Scene after Presentation Mode");
        std::cout<<"Viewport maximize, presentation, dock restoration and keyboard routing passed\n";
    }
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    ImGui::DestroyContext();
}
