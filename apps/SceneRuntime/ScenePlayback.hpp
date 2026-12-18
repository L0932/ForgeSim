#pragma once

#include <ForgeSim/Platform/GlfwWindow.hpp>
#include <filesystem>
#include <memory>
#include <optional>

namespace ForgeSim
{
    // Requires a current OpenGL context throughout its lifetime.
    class ScenePlayback final
    {
    public:
        explicit ScenePlayback(const std::filesystem::path& scenePath,
            const std::optional<std::filesystem::path>& assetRoot = std::nullopt);
        ~ScenePlayback();

        void DrawFrame(Platform::GlfwWindow& window, float deltaSeconds);

    private:
        struct State;
        std::unique_ptr<State> m_State;
    };
}
