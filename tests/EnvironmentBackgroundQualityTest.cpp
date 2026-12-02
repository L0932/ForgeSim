#include "EnvironmentBackgroundQuality.hpp"
#include "EditorSession.hpp"
#include "SceneDocumentIO.hpp"
#include "SceneSerializer.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <nlohmann/json.hpp>

namespace fs = std::filesystem;
using namespace ForgeSim::Sandbox;
void Require(bool valid, const char* message) { if (!valid) throw std::runtime_error(message); }
int main()
{
    const auto root = fs::temp_directory_path() / ("ForgeSimBackground-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    try
    {
        fs::create_directories(root);
        Require(SceneDocument{}.rendering.backgroundFaceSize == 2048, "New scene must default to 2048.");
        EditorSession session(SceneDocument{}, root);
        for (const auto size : EnvironmentBackgroundQuality::SupportedFaceSizes)
        {
            const auto before = session.Scene().RenderingSettings().backgroundFaceSize;
            auto settings = session.Scene().RenderingSettings();
            settings.backgroundFaceSize = size;
            Require(!session.Scene().TrySetRenderingSettings(settings), "Supported scene quality was rejected.");
            if (size != before) Require(session.HasUnsavedChanges(), "Changing quality did not mark scene dirty.");
            const auto path = root / (std::to_string(size) + ".scene.json");
            session.SaveAs(path);
            Require(!session.HasUnsavedChanges(), "Save did not clear quality dirty state.");
            const auto reopened = session.PrepareOpen(path);
            Require(reopened.Scene().RenderingSettings().backgroundFaceSize == size,
                "Saved background quality did not survive scene reopen.");
            const auto json = nlohmann::json::parse(SerializeSceneDocument(reopened.Scene().ToDocument()));
            Require(json["rendering"]["environment"]["backgroundFaceSize"] == size,
                "Background quality was not written into scene JSON.");
        }
        Require(session.PrepareOpen(root / "512.scene.json").Scene().RenderingSettings().backgroundFaceSize == 512 &&
            session.PrepareOpen(root / "2048.scene.json").Scene().RenderingSettings().backgroundFaceSize == 2048,
            "Different scenes did not preserve independent background resolutions.");
        auto legacy = nlohmann::json::parse(SerializeSceneDocument(SceneDocument{}));
        legacy["rendering"]["environment"].erase("backgroundFaceSize");
        Require(DeserializeSceneDocument(legacy.dump()).rendering.backgroundFaceSize == 2048,
            "Legacy scene without a saved resolution must default to 2048.");
        legacy["rendering"].erase("environment");
        Require(DeserializeSceneDocument(legacy.dump()).rendering.backgroundFaceSize == 2048,
            "Legacy scene without environment settings must default to 2048.");
        const auto clean = SerializeSceneDocument(session.Scene().ToDocument());
        for (const auto size : {0u, 256u, 513u, 4096u})
        {
            auto settings = session.Scene().RenderingSettings();
            settings.backgroundFaceSize = size;
            Require(session.Scene().TrySetRenderingSettings(settings).has_value(), "Unsupported quality was accepted.");
            Require(SerializeSceneDocument(session.Scene().ToDocument()) == clean && !session.HasUnsavedChanges(),
                "Rejected quality changed active scene or dirty state.");
        }
        for (const auto& value : nlohmann::json::array({-1, 0, 4096, "2048", 1024.0, nullptr, 4294967808ULL}))
        {
            auto invalid = nlohmann::json::parse(clean);
            invalid["rendering"]["environment"]["backgroundFaceSize"] = value;
            bool rejected = false;
            try { (void)DeserializeSceneDocument(invalid.dump()); } catch (const std::exception&) { rejected = true; }
            Require(rejected, "Invalid serialized quality was accepted.");
        }
        Require(EnvironmentBackgroundQuality::TexelBytes(512) == 12582900 &&
            EnvironmentBackgroundQuality::TexelBytes(1024) == 50331636 &&
            EnvironmentBackgroundQuality::TexelBytes(2048) == 201326580, "Cubemap byte estimate incorrect.");
        Require(EnvironmentBackgroundQuality::LightingFaceSize == 512 &&
            EnvironmentBackgroundQuality::DiffuseFaceSize == 32 &&
            EnvironmentBackgroundQuality::SpecularFaceSize == 128, "Lighting dimensions changed with scene default.");
        fs::remove_all(root); return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        std::error_code ignored; fs::remove_all(root, ignored); return 1;
    }
}
