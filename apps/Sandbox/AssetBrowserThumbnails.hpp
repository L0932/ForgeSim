#pragma once
#include <ForgeSim/Editor/AssetBrowser.hpp>
#include <ForgeSim/Assets/ImageLoader.hpp>
#include <ForgeSim/Renderer/OpenGL/Texture2D.hpp>
#include <chrono>
#include <future>
#include <map>
#include <optional>

namespace ForgeSim::Sandbox
{
    // Decode one visible image at a time off-thread. Upload and destroy all GL
    // textures on the editor thread. Bound success and failure entries together.
    class AssetBrowserThumbnails final
    {
    public:
        struct Preview
        {
            std::optional<Renderer::OpenGL::Texture2D> texture;
            float aspect = 1;
            std::string message;
            std::uint64_t used = 0;
        };
        void Reset()
        {
            ++m_Generation;
            m_Entries.clear();
            m_DeferredError.reset();
            // Do not block a project switch waiting for a decoder. Discard its
            // result by generation when ready; destruction joins on app exit.
        }
        void BeginFrame()
        {
            ++m_Frame;
            if (m_DeferredError)
            {
                Insert(m_JobPath).message = std::move(*m_DeferredError);
                m_DeferredError.reset();
            }
            if (!m_Work.valid() || m_Work.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
            auto result = m_Work.get();
            if (m_JobGeneration != m_Generation) return;
            auto& preview = Insert(m_JobPath);
            preview.message = std::move(result.error);
            if (result.image)
            {
                try
                {
                    const auto& image = *result.image;
                    preview.texture.emplace(image.width, image.height, image.pixels,
                        Renderer::OpenGL::TextureColorSpace::Linear);
                    preview.aspect = static_cast<float>(image.width) / static_cast<float>(image.height);
                }
                catch (const std::exception& error) { preview.message = error.what(); }
            }
        }
        const Preview* Request(const std::filesystem::path& path, const std::filesystem::path& root)
        {
            if (const auto it = m_Entries.find(path); it != m_Entries.end())
            { it->second.used = m_Frame; return &it->second; }
            if (m_Work.valid() || m_DeferredError) return nullptr;
            m_JobPath = path;
            m_JobGeneration = m_Generation;
            try
            {
                m_Work = std::async(std::launch::async, [path, root]
                {
                    Result result;
                    try
                    {
                        Editor::AssetBrowser browser;
                        browser.SetRoot(root);
                        if (!browser.Contains(path)) throw std::runtime_error("Image is outside the active asset root.");
                        // Resolve once before opening, including in-root aliases.
                        result.image = Assets::LoadImageThumbnail(std::filesystem::canonical(path));
                    }
                    catch (const std::exception& error) { result.error = error.what(); }
                    return result;
                });
            }
            catch (const std::exception& error) { m_DeferredError = error.what(); }
            return nullptr;
        }
    private:
        struct Result { std::optional<Assets::ImageData> image; std::string error; };
        Preview& Insert(const std::filesystem::path& path)
        {
            if (m_Entries.size() >= 128)
            {
                const auto oldest = std::min_element(m_Entries.begin(), m_Entries.end(),
                    [](const auto& a, const auto& b) { return a.second.used < b.second.used; });
                m_Entries.erase(oldest);
            }
            auto& entry = m_Entries[path]; entry.used = m_Frame; return entry;
        }
        std::map<std::filesystem::path, Preview> m_Entries;
        std::future<Result> m_Work;
        std::optional<std::string> m_DeferredError;
        std::filesystem::path m_JobPath;
        std::uint64_t m_Frame = 0, m_Generation = 0, m_JobGeneration = 0;
    };
}
