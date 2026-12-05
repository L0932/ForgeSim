#include <ForgeSim/Assets/ModelAssetImport.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <fstream>
#include <limits>
#include <set>
#include <stdexcept>
#include <string>

namespace ForgeSim::Assets
{
    namespace
    {
        namespace fs = std::filesystem;
        using Json = nlohmann::json;
        constexpr std::uintmax_t maximumDocumentBytes = 64 * 1024 * 1024;

        std::string Lower(std::string value)
        {
            for (auto& c : value)
                if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
            return value;
        }

        bool Within(const fs::path& path, const fs::path& root)
        {
            const auto relative = path.lexically_relative(root);
            return !relative.empty() && !relative.is_absolute() &&
                *relative.begin() != "..";
        }

        std::uint32_t Read32(std::istream& input)
        {
            std::array<unsigned char, 4> bytes{};
            if (!input.read(reinterpret_cast<char*>(bytes.data()), 4))
                throw std::runtime_error("Truncated GLB header.");
            return static_cast<std::uint32_t>(bytes[0]) |
                (static_cast<std::uint32_t>(bytes[1]) << 8) |
                (static_cast<std::uint32_t>(bytes[2]) << 16) |
                (static_cast<std::uint32_t>(bytes[3]) << 24);
        }

        Json ReadDocument(const fs::path& model, std::uintmax_t* glbTailOffset = nullptr)
        {
            std::ifstream input{model, std::ios::binary};
            if (!input) throw std::runtime_error("Cannot read model for import.");
            auto size = fs::file_size(model);
            if (Lower(model.extension().string()) == ".glb")
            {
                if (Read32(input) != 0x46546c67 || Read32(input) != 2)
                    throw std::runtime_error("Expected a glTF 2 GLB model.");
                if (Read32(input) != size || size < 20)
                    throw std::runtime_error("Invalid GLB length.");
                const auto length = Read32(input);
                if (Read32(input) != 0x4e4f534a || length > size - 20 || length % 4 != 0)
                    throw std::runtime_error("Invalid GLB JSON chunk.");
                if (glbTailOffset) *glbTailOffset = 20 + std::uintmax_t{length};
                size = length;
            }
            if (size == 0 || size > maximumDocumentBytes)
                throw std::runtime_error("Model JSON exceeds the 64 MiB import limit.");
            std::string text(static_cast<std::size_t>(size), '\0');
            if (!input.read(text.data(), static_cast<std::streamsize>(size)))
                throw std::runtime_error("Cannot read model JSON.");
            auto document = Json::parse(text);
            if (!document.is_object() || !document.contains("asset") ||
                document.at("asset").value("version", std::string{}) != "2.0")
                throw std::runtime_error("Expected a glTF 2.0 document.");
            return document;
        }

        int Hex(char c)
        {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return -1;
        }

        fs::path DecodeUri(const std::string& uri)
        {
            std::string decoded;
            for (std::size_t i = 0; i < uri.size(); ++i)
            {
                auto c = uri[i];
                if (c == '%')
                {
                    if (i + 2 >= uri.size() || Hex(uri[i + 1]) < 0 || Hex(uri[i + 2]) < 0)
                        throw std::runtime_error("Invalid percent escape in model URI.");
                    c = static_cast<char>(Hex(uri[i + 1]) * 16 + Hex(uri[i + 2]));
                    i += 2;
                }
                if (static_cast<unsigned char>(c) < 32 ||
                    std::string{":\\?#<>|\"*"}.find(c) != std::string::npos)
                    throw std::runtime_error("Model dependency must use a portable relative URI.");
                decoded += c;
            }
            const fs::path path{std::u8string{decoded.begin(), decoded.end()}};
            if (path.empty() || path.is_absolute() || path.has_root_name())
                throw std::runtime_error("Model dependency must use a relative URI.");
            for (const auto& component : path)
                if (component.empty() || component == ".." || component == "." ||
                    component.native().back() == fs::path::value_type{' '} ||
                    component.native().back() == fs::path::value_type{'.'})
                    throw std::runtime_error("Model dependencies must remain beneath the model folder.");
            for (const auto& component : path)
            {
                const auto utf8 = component.generic_u8string();
                const std::string name{utf8.begin(), utf8.end()};
                const auto base = Lower(name.substr(0, name.find('.')));
                if (base == "con" || base == "prn" || base == "aux" || base == "nul" ||
                    (base.size() == 4 && (base.starts_with("com") || base.starts_with("lpt")) &&
                        base[3] >= '1' && base[3] <= '9'))
                    throw std::runtime_error("Model dependency uses a reserved Windows filename.");
            }
            return path;
        }

        // Do not silently omit extension-provided image URIs (e.g. alternate
        // texture sources). Standard buffer/image URIs are the supported subset.
        void RejectExtensionUris(const Json& value, bool extension = false)
        {
            if (value.is_object())
                for (const auto& [key, child] : value.items())
                {
                    if (extension && key == "uri")
                        throw std::runtime_error("Import of extension-provided URIs is not supported yet.");
                    RejectExtensionUris(child, extension || key == "extensions");
                }
            else if (value.is_array())
                for (const auto& child : value) RejectExtensionUris(child, extension);
        }
    }

    ModelImportPlan PlanModelImport(const std::filesystem::path& selected)
    {
        const auto model = fs::canonical(selected);
        const auto extension = Lower(model.extension().string());
        if (!fs::is_regular_file(model) || (extension != ".gltf" && extension != ".glb"))
            throw std::runtime_error("Choose a glTF or GLB model.");
        const auto document = ReadDocument(model);
        RejectExtensionUris(document);
        ModelImportPlan plan{model, {}, 0};
        std::set<std::string> names;
        const auto add = [&](const fs::path& source, const fs::path& relative)
        {
            const auto portable = relative.generic_u8string();
            const std::string key{portable.begin(), portable.end()};
            if (!names.insert(Lower(key)).second)
            {
                const auto found = std::find_if(plan.files.begin(), plan.files.end(),
                    [&](const auto& file) { return file.relativePath == relative; });
                if (found != plan.files.end()) return;
                throw std::runtime_error("Model dependency paths collide on Windows.");
            }
            for (const auto& file : plan.files)
            {
                const auto previous = file.relativePath.generic_u8string();
                const auto previousKey = Lower(std::string{previous.begin(), previous.end()});
                const auto currentKey = Lower(key);
                if (currentKey.starts_with(previousKey + "/") ||
                    previousKey.starts_with(currentKey + "/"))
                    throw std::runtime_error("Model dependency file and directory paths conflict.");
            }
            if (!fs::is_regular_file(source))
                throw std::runtime_error("Model dependency is missing or is not a regular file.");
            const auto size = fs::file_size(source);
            if (size > std::numeric_limits<std::uintmax_t>::max() - plan.sourceBytes)
                throw std::runtime_error("Model import size overflow.");
            plan.sourceBytes += size;
            plan.files.push_back({source, relative});
        };
        // Validate the model filename under the same portable-path rules.
        const auto modelName = model.filename().generic_u8string();
        // Filenames are not URIs: escape literal percent before URI validation.
        std::string escaped;
        for (const auto c : modelName) escaped += c == u8'%' ? "%25" : std::string(1, static_cast<char>(c));
        (void)DecodeUri(escaped);
        add(model, model.filename());
        for (const auto* collection : {"buffers", "images"})
        {
            if (!document.contains(collection)) continue;
            const auto& entries = document.at(collection);
            if (!entries.is_array()) throw std::runtime_error("Invalid glTF dependency collection.");
            for (const auto& entry : entries)
            {
                if (!entry.is_object()) throw std::runtime_error("Invalid glTF dependency entry.");
                if (!entry.contains("uri")) continue;
                const auto uri = entry.at("uri").get<std::string>();
                if (uri.starts_with("data:")) continue;
                const auto relative = DecodeUri(uri);
                const auto source = fs::canonical(model.parent_path() / relative);
                if (!Within(source, model.parent_path()))
                    throw std::runtime_error("Model dependency resolves outside the model folder.");
                add(source, relative);
            }
        }
        return plan;
    }

    ModelAssetCopy CopyModelAssets(const std::filesystem::path& model,
        const std::filesystem::path& projectRoot, ModelCopyMode mode)
    {
        const auto plan = PlanModelImport(model);
        const auto root = fs::canonical(projectRoot);
        if (!fs::is_directory(root)) throw std::runtime_error("Choose an existing project folder.");
        if (mode == ModelCopyMode::ReuseProjectAsset && Within(plan.model, root)) return {plan.model.lexically_relative(root), std::nullopt};
        const auto models = root / "models";
        fs::create_directories(models);
        if (!Within(fs::canonical(models), root))
            throw std::runtime_error("Project models folder resolves outside the project.");
        for (unsigned suffix = 0; suffix < 10000; ++suffix)
        {
            auto name = plan.model.stem();
            if (suffix != 0) name += fs::path{"_" + std::to_string(suffix)};
            const auto destination = models / name;
            // Reserve a fresh directory; never copy into an existing asset set.
            if (!fs::create_directory(destination)) continue;
            try
            {
                for (const auto& file : plan.files)
                {
                    const auto target = destination / file.relativePath;
                    fs::create_directories(target.parent_path());
                    fs::copy_file(file.source, target, fs::copy_options::none);
                }
                // Verify the copied document still resolves all supported dependencies.
                (void)PlanModelImport(destination / plan.model.filename());
                return {(destination / plan.model.filename()).lexically_relative(root), destination};
            }
            catch (...)
            {
                std::error_code ignored;
                fs::remove_all(destination, ignored);
                throw;
            }
        }
        throw std::runtime_error("Cannot find an unused model import folder.");
    }

    void RemoveModelNodeFromCopy(const fs::path& model, std::size_t node,
        std::optional<std::size_t> parent, std::span<const std::size_t> activeRoots)
    {
        std::uintmax_t tailOffset = 0;
        auto document = ReadDocument(model, &tailOffset);
        if (!document.contains("scene"))
        {
            // The importer treats parentless nodes as roots when no scene is
            // selected. Make that root list explicit before removing an edge.
            if (!document.contains("scenes")) document["scenes"] = Json::array();
            document["scene"] = document["scenes"].size();
            document["scenes"].push_back({{"nodes", Json(std::vector<std::size_t>(activeRoots.begin(), activeRoots.end()))}});
        }
        auto& siblings = parent ? document.at("nodes").at(*parent).at("children")
            : document.at("scenes").at(document.at("scene").get<std::size_t>()).at("nodes");
        const auto found = std::find(siblings.begin(), siblings.end(), Json(node));
        if (found == siblings.end()) throw std::runtime_error("The selected model node is unavailable.");
        if (!parent && siblings.size() == 1)
            throw std::runtime_error("Delete the model instance to remove its only root.");
        siblings.erase(found);

        auto json = document.dump();
        if (tailOffset != 0)
            while (json.size() % 4 != 0) json += ' ';
        if (json.size() > maximumDocumentBytes)
            throw std::length_error("Edited model JSON exceeds the import limit.");

        auto temporary = model;
        temporary += ".node-edit";
        if (fs::exists(temporary)) throw std::runtime_error("Model dependencies occupy the node edit path.");
        std::ofstream output(temporary, std::ios::binary);
        if (!output) throw std::runtime_error("Cannot write the edited model copy.");
        if (tailOffset != 0)
        {
            const auto tailSize = fs::file_size(model) - tailOffset;
            const auto total = 20 + static_cast<std::uintmax_t>(json.size()) + tailSize;
            if (total > std::numeric_limits<std::uint32_t>::max())
                throw std::length_error("Edited model exceeds the GLB container limit.");
            const auto word = [&](std::uint32_t value)
            {
                for (unsigned shift = 0; shift < 32; shift += 8)
                    output.put(static_cast<char>((value >> shift) & 0xff));
            };
            word(0x46546c67);
            word(2);
            word(static_cast<std::uint32_t>(total));
            word(static_cast<std::uint32_t>(json.size()));
            word(0x4e4f534a);
        }
        output.write(json.data(), static_cast<std::streamsize>(json.size()));
        if (tailOffset != 0 && fs::file_size(model) > tailOffset)
        {
            std::ifstream input(model, std::ios::binary);
            if (!input.seekg(static_cast<std::streamoff>(tailOffset)))
                throw std::runtime_error("Cannot read the GLB binary chunks.");
            output << input.rdbuf();
        }
        output.close();
        if (!output) throw std::runtime_error("Cannot save the edited model copy.");
        // Both files are in the fresh directory owned by the staging caller.
        fs::remove(model);
        fs::rename(temporary, model);
    }

    std::filesystem::path CopyModelIntoProject(const std::filesystem::path& model,
        const std::filesystem::path& projectRoot)
    {
        return CopyModelAssets(model, projectRoot).relativeModel;
    }
}
