#pragma once
#include <ForgeSim/Editor/AssetBrowser.hpp>

namespace ForgeSim::Editor
{
    inline constexpr char ModelAssetDragType[] = "FORGESIM_MODEL";

    // Two UTF-8 fields separated by NUL. Include the source root so a project
    // switch invalidates a pending drag, even when project roots overlap.
    inline std::string EncodeModelAssetDrag(const std::filesystem::path& root,
        const std::filesystem::path& model)
    {
        return AssetBrowserText(root) + '\0' + AssetBrowserText(model.lexically_relative(root));
    }
}
