#include "SceneAssetTransfer.hpp"
#include "SceneAssetPath.hpp"

#include <ForgeSim/Assets/ModelAssetImport.hpp>

#include <limits>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <type_traits>
#include <fstream>

namespace ForgeSim::Sandbox
{
    namespace
    {
        namespace fs = std::filesystem;

        fs::path ReferencePath(const std::string& text)
        {
            if (!IsValidSceneAssetPath(text))
                throw std::runtime_error("Cannot transfer an invalid project asset reference: " + text);
            return fs::path{std::u8string{text.begin(), text.end()}};
        }

        std::string Key(const fs::path& path)
        {
            const auto utf8 = path.generic_u8string();
            std::string text{utf8.begin(), utf8.end()};
            // Keep plans portable between case-sensitive systems and Windows.
            for (auto& c : text)
                if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
            return text;
        }

        bool Inside(const fs::path& source, const fs::path& root)
        {
            auto directory = source.parent_path();
            for (;;)
            {
                if (fs::equivalent(directory, root)) return true;
                const auto parent = directory.parent_path();
                if (parent == directory) return false;
                directory = parent;
            }
        }
    }

    SceneAssetTransferPlan PlanSceneAssetTransfer(const SceneDocument& document,
        const std::filesystem::path& sourceRoot)
    {
        const auto root = fs::canonical(sourceRoot);
        if (!fs::is_directory(root)) throw std::runtime_error("Scene asset root must be a directory.");
        SceneAssetTransferPlan plan{root, {}, 0, 0};
        std::map<std::string, std::size_t> files;
        std::set<std::string> models;
        const auto add = [&](const fs::path& sourcePath, const fs::path& relative)
        {
            const auto utf8 = relative.generic_u8string();
            (void)ReferencePath(std::string{utf8.begin(), utf8.end()});
            const auto source = fs::canonical(sourcePath);
            if (!fs::is_regular_file(source) || !Inside(source, root))
                throw std::runtime_error("Scene dependency must be a regular file inside the project: " + sourcePath.string());
            const auto key = Key(relative);
            if (const auto existing = files.find(key); existing != files.end())
            {
                const auto& previous = plan.files[existing->second];
                if (previous.relativePath != relative || !fs::equivalent(previous.source, source))
                    throw std::runtime_error("Scene asset paths conflict on Windows: " + relative.string());
                return;
            }
            for (const auto& [previous, index] : files)
            {
                (void)index;
                if (key.starts_with(previous + "/") || previous.starts_with(key + "/"))
                    throw std::runtime_error("Scene asset file/directory paths conflict: " + relative.string());
            }
            const auto size = fs::file_size(source);
            if (size > std::numeric_limits<std::uintmax_t>::max() - plan.sourceBytes)
                throw std::runtime_error("Scene transfer size overflow.");
            files.emplace(key, plan.files.size());
            plan.files.push_back({source, relative, size});
            plan.sourceBytes += size;
        };
        for (const auto& object : document.objects)
        {
            if (object.modelPath != BuiltinCubeReference && object.modelPath != EmptyGroupReference)
            {
                const auto reference = ReferencePath(object.modelPath);
                if (models.insert(object.modelPath).second)
                {
                    const auto source = fs::canonical(root / reference);
                    if (!Inside(source, root))
                        throw std::runtime_error("Model resolves outside the scene project: " + object.modelPath);
                    const auto model = [&]
                    {
                        try { return Assets::PlanModelImport(source); }
                        catch (const std::exception& error)
                        {
                            throw std::runtime_error(object.modelPath + ": " + error.what());
                        }
                    }();
                    ++plan.modelCount;
                    // Preserve the scene's authored model reference, including
                    // its filename; dependencies retain relative URI layouts.
                    add(model.files.front().source, reference);
                    for (std::size_t i = 1; i < model.files.size(); ++i)
                        add(model.files[i].source, reference.parent_path() / model.files[i].relativePath);
                }
            }
            for (const auto& [materialIndex, height] : object.displacement)
            {
                (void)materialIndex;
                if (!height.heightAsset.empty())
                {
                    const auto reference = ReferencePath(height.heightAsset);
                    add(root / reference, reference);
                }
            }
        }
        if (document.rendering.environmentSource == SceneEnvironmentSource::ProjectAsset)
        {
            const auto reference = ReferencePath(document.rendering.environmentAsset);
            add(root / reference, reference);
        }
        return plan;
    }

    StagedSceneAssetTransfer::StagedSceneAssetTransfer(SceneDocument document,
        std::filesystem::path destinationRoot)
        : m_Document(std::move(document)), m_Root(std::move(destinationRoot)) {}

    StagedSceneAssetTransfer::~StagedSceneAssetTransfer()
    {
        for (const auto& directory : m_NewSnapshots)
        {
            std::error_code ignored;
            std::filesystem::remove_all(directory, ignored);
        }
        if (m_OwnsManifest)
        {
            std::error_code ignored;
            std::filesystem::remove(m_Manifest, ignored);
        }
        if (m_OwnsDirectory)
        {
            std::error_code ignored;
            std::filesystem::remove_all(m_Directory, ignored);
        }
    }

    StagedSceneAssetTransfer::StagedSceneAssetTransfer(StagedSceneAssetTransfer&& other) noexcept
        : m_Document(std::move(other.m_Document)), m_Root(std::move(other.m_Root)),
          m_Directory(std::move(other.m_Directory)),
          m_OwnsDirectory(std::exchange(other.m_OwnsDirectory, false)),
          m_NewSnapshots(std::exchange(other.m_NewSnapshots, {})),
          m_Manifest(std::move(other.m_Manifest)),
          m_OwnsManifest(std::exchange(other.m_OwnsManifest, false))
    {
        static_assert(std::is_nothrow_move_constructible_v<SceneDocument>);
        static_assert(std::is_nothrow_move_constructible_v<std::filesystem::path>);
    }

    void StagedSceneAssetTransfer::CreateProjectManifest()
    {
        if (m_OwnsManifest) return;
        m_Manifest = m_Root / "ForgeSim.project.json";
        fs::path temporaryDirectory;
        for (unsigned suffix = 0; suffix < 10000; ++suffix)
        {
            const auto candidate = m_Root / (".forgesim-transfer-manifest-" + std::to_string(suffix));
            if (fs::create_directory(candidate)) { temporaryDirectory = candidate; break; }
        }
        if (temporaryDirectory.empty()) throw std::runtime_error("Cannot prepare project manifest.");
        struct Cleanup
        {
            fs::path path;
            ~Cleanup() { std::error_code ignored; fs::remove_all(path, ignored); }
        } cleanup{temporaryDirectory};
        const auto temporary = temporaryDirectory / "manifest.json";
        {
            std::ofstream output{temporary, std::ios::binary};
            output << "{\n  \"version\": 1,\n  \"assetRoot\": \".\"\n}\n";
            output.close();
            if (!output) throw std::runtime_error("Cannot write destination project manifest.");
        }
        fs::copy_file(temporary, m_Manifest, fs::copy_options::none);
        m_OwnsManifest = true;
    }

    StagedSceneAssetTransfer StageSceneAssetTransfer(const SceneDocument& document,
        const std::filesystem::path& sourceRoot, const std::filesystem::path& destinationRoot)
    {
        const auto plan = PlanSceneAssetTransfer(document, sourceRoot);
        const auto destination = fs::canonical(destinationRoot);
        if (!fs::is_directory(destination) || fs::equivalent(plan.sourceRoot, destination))
            throw std::runtime_error("Choose a different existing destination project root.");
        StagedSceneAssetTransfer staged{document, destination};
        if (plan.files.empty()) return staged;
        auto ordinary = document;
        std::map<std::string, std::string> snapshots;
        for (auto& object : ordinary.objects)
        {
            if (!object.detachedModel) continue;
            snapshots.try_emplace(object.modelPath);
            object.modelPath = BuiltinCubeReference;
        }

        const auto ordinaryPlan = snapshots.empty() ? plan : PlanSceneAssetTransfer(ordinary, plan.sourceRoot);
        staged.m_NewSnapshots.reserve(snapshots.size());
        for (auto& [source, stored] : snapshots)
        {
            auto copy = Assets::CopyModelAssets(plan.sourceRoot / ReferencePath(source),
                destination, Assets::ModelCopyMode::DetachedSnapshot);
            if (copy.createdDirectory) staged.m_NewSnapshots.push_back(std::move(*copy.createdDirectory));
            const auto utf8 = copy.relativeModel.generic_u8string();
            stored.assign(utf8.begin(), utf8.end());
        }

        if (!ordinaryPlan.files.empty())
        {
            const auto parent = destination / "imports";
            const auto plannedParent = fs::weakly_canonical(parent).lexically_relative(destination);
            const auto bytes = plannedParent.generic_u8string();
            if (!IsValidSceneAssetPath(std::string{bytes.begin(), bytes.end()}))
                throw std::runtime_error("Scene transfer folder must remain inside the destination project.");
            fs::create_directories(parent);
            for (unsigned suffix = 0; suffix < 10000; ++suffix)
            {
                staged.m_Directory = parent / (suffix == 0 ? "scene" : "scene-" + std::to_string(suffix));
                if (!fs::create_directory(staged.m_Directory)) continue;
                staged.m_OwnsDirectory = true;
                break;
            }
            if (!staged.m_OwnsDirectory)
                throw std::runtime_error("Cannot reserve a fresh scene transfer folder.");
            if (!Inside(staged.m_Directory / "probe", destination))
                throw std::runtime_error("Scene transfer folder resolved outside the destination project.");
            for (const auto& file : ordinaryPlan.files)
            {
                const auto target = staged.m_Directory / file.relativePath;
                fs::create_directories(target.parent_path());
                fs::copy_file(file.source, target, fs::copy_options::none);
                if (fs::file_size(target) != file.bytes)
                    throw std::runtime_error("A source asset changed size while transferring the scene.");
            }
        }
        const auto prefix = staged.m_Directory.empty() ? fs::path{} : staged.m_Directory.lexically_relative(destination);
        const auto rewrite = [&](const std::string& reference)
        {
            const auto relative = prefix / ReferencePath(reference);
            const auto text = relative.generic_u8string();
            return std::string{text.begin(), text.end()};
        };
        for (auto& object : staged.m_Document.objects)
        {
            if (object.detachedModel) object.modelPath = snapshots.at(object.modelPath);
            else if (object.modelPath != BuiltinCubeReference && object.modelPath != EmptyGroupReference)
                object.modelPath = rewrite(object.modelPath);
            for (auto& [materialIndex, height] : object.displacement)
            {
                (void)materialIndex;
                if (!height.heightAsset.empty()) height.heightAsset = rewrite(height.heightAsset);
            }
        }
        if (staged.m_Document.rendering.environmentSource == SceneEnvironmentSource::ProjectAsset)
            staged.m_Document.rendering.environmentAsset = rewrite(staged.m_Document.rendering.environmentAsset);
        // Verify the destination copy is self-contained before the caller saves it.
        (void)PlanSceneAssetTransfer(staged.m_Document, destination);
        return staged;
    }

}
