#include "ScenePlayback.hpp"
#include "PlayerPackage.hpp"
#include <ForgeSim/Platform/ApplicationPaths.hpp>

#include <chrono>
#include <iostream>
#include <glad/gl.h>
#include <stdexcept>

#ifdef _WIN32
int wmain(int argc, wchar_t** argv)
#else
int main(int argc, char** argv)
#endif
{
    try
    {
        const bool once = argc > 1 && std::filesystem::path(argv[argc - 1]) == "--one-frame";
        const int paths = argc - 1 - (once ? 1 : 0);
        if (paths > 1 || (paths == 1 && std::filesystem::path(argv[1]) == "--one-frame"))
        {
            std::cerr << "Usage: ForgeSimPlayer [scene-path] [--one-frame]\n";
            return 2;
        }

        std::filesystem::path scene;
        std::optional<std::filesystem::path> root;
        if (paths == 0)
        {
            const auto package = ForgeSim::LoadPlayerPackage(ForgeSim::Platform::ExecutableDirectory());
            scene = package.startupScene;
            root = package.assetRoot;
        }
        else scene = argv[1];

        using Clock = std::chrono::steady_clock;
        ForgeSim::Platform::GlfwWindow window({1280, 720, "ForgeSim Player"});
        ForgeSim::ScenePlayback playback(scene, root);
        if (!once) window.Show();
        auto previous = Clock::now();
        while (!window.ShouldClose())
        {
            window.PollEvents();
            if (window.ShouldClose()) break;
            if (!window.GetFramebufferExtent().IsDrawable())
            {
                if (once) return 1;
                window.WaitEvents();
                previous = Clock::now();
                continue;
            }
            const auto now = Clock::now();
            playback.DrawFrame(window, std::chrono::duration<float>(now - previous).count());
            previous = now;
            window.SwapBuffers();
            if (once)
            {
                glFinish();
                if (glGetError() != GL_NO_ERROR)
                    throw std::runtime_error("OpenGL error during first frame");
                return 0;
            }
        }
        if (once) return 1;
    }
    catch (const std::exception& error)
    {
        std::cerr << "ForgeSimPlayer: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
