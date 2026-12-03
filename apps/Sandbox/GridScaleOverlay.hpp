#pragma once

#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>
#include <string>

namespace ForgeSim::Sandbox
{
    [[nodiscard]] inline std::string FormatGridDistance(double meters)
    {
        if (!std::isfinite(meters) || meters <= 0) return "unavailable";
        double divisor = 1;
        const char* unit = "m";
        if (meters >= 1000) { divisor=1000; unit="km"; }
        else if (meters < .001) { divisor=.000001; unit="\xC2\xB5m"; }
        else if (meters < .01) { divisor=.001; unit="mm"; }
        else if (meters < 1) { divisor=.01; unit="cm"; }
        std::ostringstream output;
        output.imbue(std::locale::classic());
        output << std::setprecision(3) << meters/divisor << ' ' << unit;
        return output.str();
    }

    // Draw-list only: the badge never steals mouse/keyboard focus from the viewport.
    inline void DrawGridScaleOverlay(ImVec2 viewportPosition, ImVec2 viewportSize,
        double minorSpacing, bool reserveFooterRow = false)
    {
        if (!std::isfinite(minorSpacing) || minorSpacing <= 0) return;
        const float scale = ImGui::GetFontSize()/13.0f;
        const float padding=8*scale, margin=12*scale;
        const float lineHeight=ImGui::GetTextLineHeight();
        std::string title = "Grid cell: " + FormatGridDistance(minorSpacing) +
            "  |  Major: " + FormatGridDistance(minorSpacing*10);
        const char* subtitle="World units: 1 unit = 1 m";
        bool compact = false;
        float iconWidth=27*scale;
        float width=std::max(ImGui::CalcTextSize(title.c_str()).x,ImGui::CalcTextSize(subtitle).x)+
            iconWidth+padding*2;
        if (width+margin*2>viewportSize.x)
        {
            compact=true; iconWidth=0;
            title="Grid: "+FormatGridDistance(minorSpacing);
            width=ImGui::CalcTextSize(title.c_str()).x+padding*2;
        }
        const float height=(compact?lineHeight:lineHeight*2+3*scale)+padding*2;
        const float footer=reserveFooterRow?lineHeight+margin:0;
        if (width+margin*2>viewportSize.x || height+margin*2+footer>viewportSize.y) return;
        const ImVec2 end{viewportPosition.x+viewportSize.x-margin,
            viewportPosition.y+viewportSize.y-margin-footer};
        const ImVec2 start{end.x-width,end.y-height};
        auto* draw=ImGui::GetWindowDrawList();
        draw->PushClipRect(viewportPosition,
            {viewportPosition.x+viewportSize.x,viewportPosition.y+viewportSize.y},true);
        draw->AddRectFilled(start,end,IM_COL32(15,19,25,215),5*scale);
        draw->AddRect(start,end,IM_COL32(112,128,148,130),5*scale);
        const ImVec2 text{start.x+padding+iconWidth,start.y+padding};
        draw->AddText(text,IM_COL32(225,232,242,255),title.c_str());
        if (!compact)
        {
            draw->AddText({text.x,text.y+lineHeight+3*scale},IM_COL32(160,175,195,255),subtitle);
            const float side=18*scale;
            const ImVec2 icon{start.x+padding,start.y+(height-side)*.5f};
            for (int index=0;index<=3;++index)
            {
                const float offset=static_cast<float>(index)*side/3;
                const auto color=index==0 || index==3?IM_COL32(165,185,210,240):IM_COL32(105,125,150,200);
                draw->AddLine({icon.x+offset,icon.y},{icon.x+offset,icon.y+side},color);
                draw->AddLine({icon.x,icon.y+offset},{icon.x+side,icon.y+offset},color);
            }
        }
        draw->PopClipRect();
    }
}
