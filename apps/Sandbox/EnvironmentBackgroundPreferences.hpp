#pragma once

#include "EnvironmentBackgroundQuality.hpp"
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

namespace ForgeSim::Sandbox
{
    // Local editor quality preference; never part of scene data or undo history.
    struct EnvironmentBackgroundPreferences
    {
        std::uint32_t faceSize = EnvironmentBackgroundQuality::DefaultFaceSize;
        void Load(const std::filesystem::path& path) noexcept
        {
            faceSize = EnvironmentBackgroundQuality::DefaultFaceSize;
            try
            {
                std::ifstream input{path};
                const auto json = nlohmann::json::parse(input, nullptr, false);
                if (!json.is_object() || !json.contains("version") || !json["version"].is_number_integer() ||
                    json["version"] != 1 || !json.contains("faceSize") || !json["faceSize"].is_number_integer()) return;
                const auto size = json["faceSize"].get<std::uint64_t>();
                for (const auto supported : EnvironmentBackgroundQuality::SupportedFaceSizes)
                    if (size == supported) { faceSize = supported; break; }
            }
            catch (...) { /* Invalid/missing preferences use the existing 512 default. */ }
        }
        [[nodiscard]] bool Save(const std::filesystem::path& path) const noexcept
        {
            try
            {
                EnvironmentBackgroundQuality::Validate(faceSize);
                if (!path.parent_path().empty()) std::filesystem::create_directories(path.parent_path());
                std::ofstream output{path, std::ios::trunc};
                if (!output) return false;
                output << nlohmann::json{{"version", 1}, {"faceSize", faceSize}}.dump(2) << '\n';
                output.close();
                return !output.fail();
            }
            catch (...) { return false; }
        }
    };
}
