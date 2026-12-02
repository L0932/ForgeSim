#include "EnvironmentBackgroundPreferences.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace ForgeSim::Sandbox;
void Require(bool valid, const char* message) { if (!valid) throw std::runtime_error(message); }
int main()
{
    const auto root = fs::temp_directory_path() / ("ForgeSimBackground-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    try
    {
        const auto file = root / "environment-background.json";
        EnvironmentBackgroundPreferences preferences;
        preferences.Load(file);
        Require(preferences.faceSize == 512, "Missing preference must keep existing quality.");
        for (const auto size : EnvironmentBackgroundQuality::SupportedFaceSizes)
        {
            preferences.faceSize = size;
            Require(preferences.Save(file), "Quality preference save failed.");
            preferences.faceSize = 0;
            preferences.Load(file);
            Require(preferences.faceSize == size, "Quality preference did not survive reopen.");
        }
        for (const auto* contents : {"broken", "[]", R"({"version":2,"faceSize":2048})",
            R"({"version":1,"faceSize":-1})", R"({"version":1,"faceSize":8192})",
            R"({"version":1,"faceSize":1024.0})", R"({"version":1,"faceSize":"2048"})",
            R"({"version":1,"faceSize":18446744073709551615})"})
        {
            std::ofstream(file) << contents;
            preferences.faceSize = 2048;
            preferences.Load(file);
            Require(preferences.faceSize == 512, "Malformed or unsupported preference was accepted.");
        }
        std::ofstream(file) << "keep";
        preferences.faceSize = 0;
        Require(!preferences.Save(file) && fs::file_size(file) == 4, "Invalid quality overwrote preferences.");
        for (const auto size : {0u, 256u, 513u, 4096u})
        {
            bool rejected = false;
            try { EnvironmentBackgroundQuality::Validate(size); } catch (const std::invalid_argument&) { rejected = true; }
            Require(rejected, "Unsupported runtime quality was accepted.");
        }
        Require(EnvironmentBackgroundQuality::TexelBytes(512) == 12582900 &&
            EnvironmentBackgroundQuality::TexelBytes(1024) == 50331636 &&
            EnvironmentBackgroundQuality::TexelBytes(2048) == 201326580, "Cubemap mip-chain byte estimate incorrect.");
        Require(EnvironmentBackgroundQuality::LightingFaceSize == 512 &&
            EnvironmentBackgroundQuality::DiffuseFaceSize == 32 &&
            EnvironmentBackgroundQuality::SpecularFaceSize == 128, "Lighting dimensions changed with background quality.");
        fs::remove_all(root); return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        std::error_code ignored; fs::remove_all(root, ignored); return 1;
    }
}
