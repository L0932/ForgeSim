#include "AssetBrowserThumbnails.hpp"
#include <atomic>
#include <fstream>
#include <iostream>
#include <thread>
#include <stdexcept>

// A fake GPU resource checks ownership without creating an OpenGL context.
namespace
{
    const auto editorThread = std::this_thread::get_id();
    std::atomic<int> liveTextures{0}, wrongThread{0}, uploads{0};
    void Require(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
}
namespace ForgeSim::Renderer::OpenGL
{
    Texture2D::Texture2D(std::uint32_t, std::uint32_t, std::span<const std::uint8_t>, TextureColorSpace)
    {
        if (std::this_thread::get_id() != editorThread) ++wrongThread;
        m_Handle = static_cast<unsigned int>(++uploads); ++liveTextures;
    }
    Texture2D::~Texture2D()
    {
        if (std::this_thread::get_id() != editorThread) ++wrongThread;
        if (m_Handle) --liveTextures;
    }
}
int main()
{
    namespace fs = std::filesystem;
    using namespace ForgeSim::Sandbox;
    const auto root = fs::temp_directory_path() / ("ForgeSimThumbCache-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    try
    {
        fs::create_directories(root);
        {
            AssetBrowserThumbnails cache;
            const auto wait = [&](const fs::path& path)
            {
                const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
                while (std::chrono::steady_clock::now() < deadline)
                {
                    cache.BeginFrame();
                    if (const auto* preview = cache.Request(path, root)) return preview;
                    std::this_thread::yield();
                }
                throw std::runtime_error("Thumbnail worker did not finish");
            };
            for (int i = 0; i < 130; ++i)
            {
                const auto path = root / (std::to_string(i) + ".ppm");
                { std::ofstream file(path, std::ios::binary); file << "P6\n1 1\n255\nabc"; }
                Require(wait(path)->texture.has_value(), "Image was not uploaded");
                Require(liveTextures <= 128, "Thumbnail texture budget exceeded");
            }
            const int before = uploads;
            const auto pending = root / "129.ppm";
            cache.Reset();
            static_cast<void>(cache.Request(pending, root));
            cache.Reset(); // Completion from the previous generation must be discarded.
            const auto missing = root / "missing.png";
            Require(!wait(missing)->message.empty(), "Missing image must retain a failure placeholder");
            Require(uploads == before, "Stale worker completion uploaded after Reset");
            const auto* failure = cache.Request(missing, root);
            Require(failure && !failure->texture, "Failed image was retried instead of cached");
            Require(wrongThread == 0, "GPU resources touched off the editor thread");
        }
        Require(liveTextures == 0, "Thumbnail cache leaked textures");
        fs::remove_all(root);
        std::cout << "Thumbnail cache bounds, generation invalidation, failures and GPU thread ownership passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::error_code ignored; fs::remove_all(root, ignored);
        std::cerr << error.what() << '\n'; return 1;
    }
}
