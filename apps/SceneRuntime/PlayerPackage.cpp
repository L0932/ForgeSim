#include "PlayerPackage.hpp"
#include "SceneAssetPath.hpp"

#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>

namespace ForgeSim
{
    namespace
    {
        namespace fs = std::filesystem;

        std::string Text(const fs::path& path)
        {
            const auto bytes = path.generic_u8string();
            return {bytes.begin(), bytes.end()};
        }

        fs::path Resolve(const fs::path& base, const std::string& value, bool directory)
        {
            if (!(directory && value == ".") && !Sandbox::IsValidSceneAssetPath(value))
                throw std::runtime_error("Expected a package-relative path using / without traversal: " + value);

            const auto candidate = base / fs::path(std::u8string(value.begin(), value.end()));
            std::error_code error;
            const auto resolved = fs::canonical(candidate, error);
            if (error)
                throw std::runtime_error(Text(candidate) + ": " + error.message());

            // Check the actual target, including junctions and symbolic links.
            const auto relative = resolved.lexically_relative(base);
            if (relative.empty() || *relative.begin() == "..")
                throw std::runtime_error("Path leaves the package: " + Text(candidate));
            if (directory ? !fs::is_directory(resolved) : !fs::is_regular_file(resolved))
                throw std::runtime_error(std::string(directory ? "Expected a directory: " : "Expected a file: ")
                    + Text(candidate));
            return resolved;
        }
    }

    PlayerPackage LoadPlayerPackage(const fs::path& directory)
    {
        const auto base = fs::canonical(directory);
        const std::string filename = "ForgeSimPlayer.json";
        const auto configuration = Resolve(base, filename, false);
        try
        {
            std::ifstream input(configuration);
            if (!input) throw std::runtime_error("Cannot read package configuration");
            const auto config = nlohmann::json::parse(input);
            if (!config.is_object() || !config.contains("version") ||
                !config.at("version").is_number_integer() || config.at("version") != 1)
                throw std::runtime_error("Expected a JSON object with integer version 1");

            const auto readPath = [&](const char* key, bool folder)
            {
                try
                {
                    if (!config.contains(key) || !config.at(key).is_string())
                        throw std::runtime_error("Required path string missing or invalid");
                    return Resolve(base, config.at(key).get<std::string>(), folder);
                }
                catch (const std::exception& error)
                {
                    throw std::runtime_error(std::string(key) + ": " + error.what());
                }
            };
            return {readPath("startupScene", false), readPath("assetRoot", true)};
        }
        catch (const std::exception& error)
        {
            throw std::runtime_error(Text(base / filename) + ": " + error.what());
        }
    }
}
