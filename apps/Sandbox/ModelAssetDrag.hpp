#pragma once
#include <ForgeSim/Editor/AssetBrowser.hpp>
#include "SceneAssetPath.hpp"
#include <optional>
#include <stdexcept>
#include <string_view>

namespace ForgeSim::Sandbox
{
    inline constexpr char ModelAssetDragType[] = "FORGESIM_MODEL";

    // Two UTF-8 fields separated by NUL. Include the source root so a project
    // switch invalidates a pending drag, even when project roots overlap.
    inline std::string EncodeModelAssetDrag(const std::filesystem::path& root,
        const std::filesystem::path& model)
    {
        return Editor::AssetBrowserText(root) + '\0' + Editor::AssetBrowserText(model.lexically_relative(root));
    }

    inline std::optional<std::filesystem::path> ResolveModelAssetDrag(
        std::string_view payload, const std::filesystem::path& activeRoot)
    {
        try
        {
            const auto split = payload.find('\0');
            if (split == std::string_view::npos || split == 0 || split + 1 >= payload.size() ||
                payload.find('\0', split + 1) != std::string_view::npos) return std::nullopt;
            const auto reference = payload.substr(split + 1);
            if (!IsValidSceneAssetPath(reference)) return std::nullopt;
            const auto pathFromUtf8 = [](std::string_view text)
            { return std::filesystem::path{std::u8string(text.begin(), text.end())}; };
            std::error_code error;
            if (!std::filesystem::equivalent(pathFromUtf8(payload.substr(0, split)), activeRoot, error) || error)
                return std::nullopt;
            Editor::AssetBrowser browser;
            browser.SetRoot(activeRoot);
            const auto path = browser.Root() / pathFromUtf8(reference);
            if (!browser.Contains(path) || !std::filesystem::is_regular_file(path, error) || error)
                return std::nullopt;
            auto extension = Editor::AssetBrowserText(path.extension());
            std::transform(extension.begin(), extension.end(), extension.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (extension != ".glb" && extension != ".gltf") return std::nullopt;
            return std::filesystem::canonical(path);
        }
        catch (const std::filesystem::filesystem_error&) { return std::nullopt; }
        catch (const std::invalid_argument&) { return std::nullopt; }
    }
}
