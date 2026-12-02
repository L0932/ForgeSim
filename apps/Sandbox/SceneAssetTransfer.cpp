#include "SceneAssetTransfer.hpp"
#include "SceneAssetPath.hpp"

#include <ForgeSim/Assets/ModelAssetImport.hpp>

#include <limits>
#include <map>
#include <set>
#include <stdexcept>
#include <string>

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
            if (object.modelPath != BuiltinCubeReference)
            {
                const auto reference = ReferencePath(object.modelPath);
                if (models.insert(object.modelPath).second)
                {
                    const auto source = fs::canonical(root / reference);
                    if (!Inside(source, root))
                        throw std::runtime_error("Model resolves outside the scene project.");
                    const auto model = Assets::PlanModelImport(source);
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
}
