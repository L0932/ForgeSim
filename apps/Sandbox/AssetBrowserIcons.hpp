#pragma once
#include <imgui.h>

namespace ForgeSim::Sandbox
{
    enum class AssetBrowserIcon { Folder, Model, Image, File };
    inline void DrawAssetBrowserIcon(ImVec2 position, float size, AssetBrowserIcon kind)
    {
        auto* draw = ImGui::GetWindowDrawList();
        const auto point = [&](float x, float y) { return ImVec2(position.x + x * size, position.y + y * size); };
        const auto color = ImGui::GetColorU32(ImGuiCol_TextDisabled);
        if (kind == AssetBrowserIcon::Folder)
        {
            draw->AddRectFilled(point(.08f,.19f), point(.50f,.43f), color, size*.04f);
            draw->AddRectFilled(point(.08f,.30f), point(.93f,.83f), color, size*.05f);
            draw->AddLine(point(.15f,.40f), point(.87f,.40f), ImGui::GetColorU32(ImGuiCol_WindowBg), 1);
        }
        else if (kind == AssetBrowserIcon::Model)
        {
            const ImVec2 top = point(.5f,.12f), left = point(.12f,.32f), right = point(.88f,.32f);
            const ImVec2 middle = point(.5f,.52f), bottom = point(.5f,.92f);
            draw->AddQuad(left,top,right,middle,color,1.5f);
            draw->AddQuad(left,middle,bottom,point(.12f,.72f),color,1.5f);
            draw->AddQuad(middle,right,point(.88f,.72f),bottom,color,1.5f);
        }
        else
        {
            draw->AddRect(point(.17f,.10f),point(.83f,.90f),color,size*.03f,0,1.5f);
            if (kind == AssetBrowserIcon::Image)
            {
                draw->AddCircleFilled(point(.65f,.32f),size*.08f,color);
                draw->AddTriangleFilled(point(.24f,.76f),point(.44f,.45f),point(.73f,.76f),color);
            }
            else for (float y : {.36f,.53f,.70f}) draw->AddLine(point(.30f,y),point(.69f,y),color,1.5f);
        }
    }
}
