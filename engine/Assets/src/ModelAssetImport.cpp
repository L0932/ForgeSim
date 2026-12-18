#include <ForgeSim/Assets/ModelAssetImport.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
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

        Json ReadDocument(const fs::path& model)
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

        bool SameFileContents(const fs::path& source, const fs::path& candidate, const fs::path& directory)
        {
            std::error_code error;
            const auto resolved = fs::canonical(candidate, error);
            if (error || !Within(resolved, directory) || !fs::is_regular_file(resolved, error) || error)
                return false;
            const auto candidateSize = fs::file_size(resolved, error);
            if (error || fs::file_size(source) != candidateSize) return false;
            std::ifstream lhs(source, std::ios::binary);
            std::ifstream rhs(resolved, std::ios::binary);
            std::array<char, 64 * 1024> a, b;
            auto remaining = candidateSize;
            while (remaining != 0)
            {
                const auto count = static_cast<std::streamsize>(std::min<std::uintmax_t>(remaining, a.size()));
                if (!lhs.read(a.data(), count) || !rhs.read(b.data(), count) ||
                    !std::equal(a.begin(), a.begin() + count, b.begin()))
                    return false;
                remaining -= static_cast<std::uintmax_t>(count);
            }
            return lhs && rhs && lhs.peek() == std::char_traits<char>::eof() &&
                rhs.peek() == std::char_traits<char>::eof();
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
                        throw std::runtime_error("Unsupported extension URI: " + child.dump());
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
                try
                {
                    const auto relative = DecodeUri(uri);
                    const auto source = fs::canonical(model.parent_path() / relative);
                    if (!Within(source, model.parent_path()))
                        throw std::runtime_error("Model dependency resolves outside the model folder.");
                    add(source, relative);
                }
                catch (const std::exception& error)
                {
                    throw std::runtime_error("Dependency '" + uri + "': " + error.what());
                }
            }
        }
        return plan;
    }

    static ModelAssetCopy CopyModel(const fs::path& model, const fs::path& projectRoot,
        ModelCopyMode mode, const fs::path& exportStem = {})
    {
        const auto plan = PlanModelImport(model);
        const auto root = fs::canonical(projectRoot);
        if (!fs::is_directory(root)) throw std::runtime_error("Choose an existing project folder.");
        if (mode == ModelCopyMode::ReuseProjectAsset && Within(plan.model, root)) return {plan.model.lexically_relative(root), std::nullopt};
        const bool snapshot = mode == ModelCopyMode::DetachedSnapshot;
        const auto models = snapshot ? root / "models" / ".detached" : root / "models";
        fs::create_directories(models);
        if (!Within(fs::canonical(models), root))
            throw std::runtime_error("Project models folder resolves outside the project.");
        for (unsigned suffix = 0; suffix < 10000; ++suffix)
        {
            auto name = exportStem.empty() ? plan.model.stem() : exportStem;
            if (suffix != 0) name += fs::path{"_" + std::to_string(suffix)};
            auto filename = plan.model.filename();
            if (!exportStem.empty())
            {
                filename = name;
                filename += plan.model.extension();
                const auto utf8 = filename.generic_u8string();
                const auto key = Lower(std::string{utf8.begin(), utf8.end()});
                if (std::ranges::any_of(plan.files, [&](const auto& file) {
                    if (file.relativePath == plan.model.filename()) return false;
                    const auto relative = file.relativePath.generic_u8string();
                    const auto dependency = Lower(std::string{relative.begin(), relative.end()});
                    return dependency == key || dependency.starts_with(key + "/");
                })) continue;
            }
            const auto destination = models / name;
            // Reserve a fresh directory; never copy into an existing asset set.
            if (!fs::create_directory(destination))
            {
                if (snapshot && fs::canonical(destination) == destination &&
                    std::ranges::all_of(plan.files, [&](const ModelImportFile& file) {
                        return SameFileContents(file.source, destination / file.relativePath, destination);
                    }))
                    return {(destination / plan.model.filename()).lexically_relative(root), std::nullopt};
                continue;
            }
            try
            {
                for (const auto& file : plan.files)
                {
                    const auto target = destination / (file.relativePath == plan.model.filename() ? filename : file.relativePath);
                    fs::create_directories(target.parent_path());
                    fs::copy_file(file.source, target, fs::copy_options::none);
                }
                // Verify the copied document still resolves all supported dependencies.
                (void)PlanModelImport(destination / filename);
                return {(destination / filename).lexically_relative(root), destination};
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

    ModelAssetCopy CopyModelAssets(const fs::path& model, const fs::path& projectRoot, ModelCopyMode mode)
    {
        return CopyModel(model, projectRoot, mode);
    }

    static fs::path ExportStem(std::string_view name)
    {
        std::string stem{name};
        for (auto& c : stem)
            if (static_cast<unsigned char>(c) < 32 || std::string_view{":/\\?#<>|\"*"}.find(c) != std::string_view::npos)
                c = '_';
        const auto first = stem.find_first_not_of(" .");
        if (first == std::string::npos) return "Extracted Model";
        stem = stem.substr(first, stem.find_last_not_of(" .") - first + 1);

        // Validate the name with its extension, including Windows device names.
        std::string escaped;
        for (const char c : stem) escaped += c == '%' ? "%25" : std::string(1, c);
        try { static_cast<void>(DecodeUri(escaped + ".gltf")); }
        catch (const std::runtime_error&) { stem.insert(0, "_"); }
        return fs::path{std::u8string{stem.begin(), stem.end()}};
    }

    ModelAssetCopy SaveModelNodes(const fs::path& model, const fs::path& projectRoot,
        std::span<const std::size_t> roots, std::span<const ModelSubtreeNode> visibleNodes, std::string_view name)
    {
        auto copy = CopyModel(model, projectRoot, ModelCopyMode::IndependentCopy, ExportStem(name));
        const auto outputPath = projectRoot / copy.relativeModel;
        try
        {
            auto document = ReadDocument(outputPath);
            if (document.contains("skins") || document.contains("animations"))
                throw std::runtime_error("Subtree export supports static models.");
            auto& nodes = document.at("nodes");
            const auto taken = [&](std::size_t index) {
                return std::ranges::any_of(visibleNodes, [index](const auto& node) { return node.index == index; });
            };
            if (roots.empty() || !std::ranges::all_of(roots, taken))
                throw std::runtime_error("The exported roots must be visible.");
            for (const auto& node : visibleNodes)
            {
                if (!std::ranges::all_of(node.transform, [](float value) { return std::isfinite(value); }))
                    throw std::runtime_error("The exported transform is invalid.");
                auto& entry = nodes.at(node.index);
                entry.erase("translation");
                entry.erase("rotation");
                entry.erase("scale");
                entry["matrix"] = node.transform;
                if (entry.contains("children"))
                {
                    auto& children = entry.at("children");
                    std::erase_if(children.get_ref<Json::array_t&>(), [&](const Json& child) {
                        return !taken(child.get<std::size_t>());
                    });
                    if (children.empty()) entry.erase("children");
                }
            }
            // Preserve buffer and material indices while removing inactive node
            // links. In particular the exported root must have no other parent.
            for (std::size_t index = 0; index < nodes.size(); ++index)
                if (!taken(index)) nodes[index] = Json::object();
            document["scenes"] = Json::array({{{"nodes", std::vector<std::size_t>{roots.begin(), roots.end()}}}});
            document["scene"] = 0;

            if (Lower(model.extension().string()) == ".glb")
            {
                // Keep the copied binary chunks and their buffer offsets intact.
                const auto staging = *copy.createdDirectory / ".export-staging";
                if (!fs::create_directory(staging))
                    throw std::runtime_error("Cannot reserve a GLB export staging directory.");
                const auto stagedPath = staging / outputPath.filename();
                std::ifstream input{outputPath, std::ios::binary};
                input.seekg(12);
                const auto previousJsonBytes = Read32(input);
                const auto tailOffset = 20ull + previousJsonBytes;
                const auto tailBytes = fs::file_size(outputPath) - tailOffset;
                input.seekg(static_cast<std::streamoff>(tailOffset));
                auto json = document.dump();
                while (json.size() % 4 != 0) json.push_back(' ');
                const auto length = 20ull + json.size() + tailBytes;
                if (length > std::numeric_limits<std::uint32_t>::max())
                    throw std::runtime_error("Exported GLB exceeds the format size limit.");
                std::ofstream output{stagedPath, std::ios::binary};
                const auto word = [&](std::uint32_t value) {
                    for (unsigned shift = 0; shift < 32; shift += 8)
                        output.put(static_cast<char>((value >> shift) & 0xff));
                };
                word(0x46546c67); word(2); word(static_cast<std::uint32_t>(length));
                word(static_cast<std::uint32_t>(json.size())); word(0x4e4f534a);
                output << json;
                if (tailBytes != 0) output << input.rdbuf();
                if (!output || output.tellp() != static_cast<std::streamoff>(length))
                    throw std::runtime_error("Could not write the exported GLB.");
                output.close();
                if (!output) throw std::runtime_error("Could not close the exported GLB.");
                input.close();
                fs::remove(outputPath);
                fs::rename(stagedPath, outputPath);
                fs::remove(staging);
            }
            else
            {
                std::ofstream output{outputPath, std::ios::binary | std::ios::trunc};
                output << document.dump(2);
                output.close();
                if (!output) throw std::runtime_error("Could not write the exported glTF.");
            }
            static_cast<void>(PlanModelImport(outputPath));
            return copy;
        }
        catch (...)
        {
            std::error_code ignored;
            fs::remove_all(*copy.createdDirectory, ignored);
            throw;
        }
    }

    std::filesystem::path CopyModelIntoProject(const std::filesystem::path& model,
        const std::filesystem::path& projectRoot)
    {
        return CopyModelAssets(model, projectRoot).relativeModel;
    }
}
