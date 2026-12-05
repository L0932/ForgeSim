#include <ForgeSim/Assets/ModelAssetImport.hpp>
#include <ForgeSim/Assets/GltfLoader.hpp>

#include <bit>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace fs = std::filesystem;
using namespace ForgeSim::Assets;

namespace
{
    void Require(bool condition, const char* message)
    {
        if (!condition) throw std::runtime_error(message);
    }

    void Write(const fs::path& path, const std::string& text)
    {
        fs::create_directories(path.parent_path());
        std::ofstream output{path, std::ios::binary};
        output << text;
        if (!output) throw std::runtime_error("Test fixture write failed.");
    }

    template<class Operation> void Reject(Operation operation)
    {
        bool failed = false;
        try { operation(); }
        catch (const std::exception&) { failed = true; }
        Require(failed, "Expected import rejection.");
    }

    void Word(std::string& bytes, unsigned value)
    {
        for (unsigned shift = 0; shift < 32; shift += 8)
            bytes += static_cast<char>((value >> shift) & 255);
    }
}

int main()
{
    const auto temp = fs::temp_directory_path() / ("ForgeSim-model-import-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    try
    {
        const auto source = temp / "source";
        const auto project = temp / "project";
        fs::create_directories(project);
        const auto model = source / "Helmet.gltf";
        const std::string json = R"({"asset":{"version":"2.0"},"buffers":[{"uri":"mesh.bin","byteLength":4}],"images":[{"uri":"textures/stone%20color.png"},{"uri":"textures/stone%20color.png"},{"uri":"data:image/png;base64,AA=="}]})";
        Write(model, json);
        Write(source / "mesh.bin", "mesh");
        Write(source / "textures/stone color.png", "pixels");
        const auto plan = PlanModelImport(model);
        Require(plan.files.size() == 3, "Repeated URI must be collected once; data URI stays embedded.");
        Require(plan.sourceBytes == json.size() + 10, "Incorrect source byte summary.");
        const auto imported = CopyModelIntoProject(model, project);
        Require(imported == fs::path{"models/Helmet/Helmet.gltf"}, "Expected portable relative model reference.");
        Require(fs::file_size(project / imported) == json.size(), "Model bytes changed.");
        Require(fs::exists(project / imported.parent_path() / "textures/stone color.png"), "Texture missing.");
        Require(PlanModelImport(project / imported).files.size() == 3, "Copied document references are broken.");
        Require(CopyModelIntoProject(project / imported, project) == imported, "In-project asset must be reused.");
        const auto receipt = CopyModelAssets(project / imported, project);
        Require(!receipt.createdDirectory && receipt.relativeModel == imported,
            "Reused assets must never be owned by a new import operation.");
        const auto independent = CopyModelAssets(project / imported, project, ModelCopyMode::IndependentCopy);
        Require(independent.createdDirectory && independent.relativeModel != imported,
            "Detaching an in-project asset must allocate a fresh directory.");
        Require(PlanModelImport(project / independent.relativeModel).files.size() == 3,
            "Independent copy needs its own buffers and textures.");
        const auto independentMesh = *independent.createdDirectory / "mesh.bin";
        Write(independentMesh, "a different mesh");
        Require(fs::file_size(project / imported.parent_path() / "mesh.bin") == 4,
            "Editing detached data must leave the original dependency unchanged.");
        fs::remove_all(*independent.createdDirectory);

        const auto fresh = CopyModelAssets(model, project);
        Require(fresh.createdDirectory && fs::exists(*fresh.createdDirectory), "Fresh copy must return cleanup ownership.");
        fs::remove_all(*fresh.createdDirectory);
        Require(fs::exists(project / imported), "Fresh copy cleanup removed original assets.");
        const auto collision = CopyModelIntoProject(model, project);
        Require(collision == fs::path{"models/Helmet_1/Helmet.gltf"}, "Collision must choose a fresh directory.");
        Require(fs::file_size(project / imported) == json.size(), "Collision overwrote original model.");

        const auto part = source / "Stand.gltf";
        const std::string partJson = R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0,2]}],"nodes":[{"children":[1]},{"mesh":0},{"mesh":0}],"meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}],"buffers":[{"uri":"triangle.bin","byteLength":36}],"bufferViews":[{"buffer":0,"byteLength":36}],"accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]}]})";
        std::string triangle;
        for (float value : {0.f,0.f,0.f, 1.f,0.f,0.f, 0.f,1.f,0.f})
            Word(triangle, std::bit_cast<unsigned>(value));
        Write(part, partJson);
        Write(source / "triangle.bin", triangle);
        const std::array visible{ModelSubtreeNode{1, {1,0,0,0, 0,1,0,0, 0,0,1,0, 3,0,0,1}}};
        const auto checkSubtree = [&](const fs::path& path)
        {
            const auto asset = LoadGltfScene(path);
            Require(asset.rootNodeIndices == std::vector<SceneNodeIndex>{1} &&
                !asset.nodes[2].meshIndex && asset.nodes[0].childIndices.empty() &&
                asset.nodes[1].localTransform.matrix == visible[0].transform,
                "Exported asset must load with only the chosen subtree and its transform.");
        };
        const auto savedPart = SaveModelNodes(part, project, std::array<std::size_t, 1>{1}, visible, "RubberWood_low");
        Require(savedPart.relativeModel == fs::path{"models/RubberWood_low/RubberWood_low.gltf"},
            "Export must use the selected node name for the folder and file.");
        checkSubtree(project / savedPart.relativeModel);
        const auto repeatedPart = SaveModelNodes(part, project, std::array<std::size_t, 1>{1}, visible, "RubberWood_low");
        Require(repeatedPart.relativeModel == fs::path{"models/RubberWood_low_1/RubberWood_low_1.gltf"},
            "Repeated export must suffix both names without overwriting.");
        const auto portablePart = SaveModelNodes(part, project, std::array<std::size_t, 1>{1}, visible, " Stand/Top. ");
        Require(portablePart.relativeModel == fs::path{"models/Stand_Top/Stand_Top.gltf"},
            "Export must produce a portable filename from the node name.");
        Require(LoadGltfScene(part).rootNodeIndices.size() == 2, "Export modified the source.");
        Require(fs::exists(*savedPart.createdDirectory / "triangle.bin"), "Export omitted external data.");

        auto partGlbJson = partJson;
        partGlbJson.erase(partGlbJson.find(R"("uri":"triangle.bin",)"), std::string_view{R"("uri":"triangle.bin",)"}.size());
        while (partGlbJson.size() % 4 != 0) partGlbJson += ' ';
        std::string partGlb;
        Word(partGlb, 0x46546c67); Word(partGlb, 2);
        Word(partGlb, static_cast<unsigned>(28 + partGlbJson.size() + triangle.size()));
        Word(partGlb, static_cast<unsigned>(partGlbJson.size())); Word(partGlb, 0x4e4f534a);
        partGlb += partGlbJson;
        Word(partGlb, static_cast<unsigned>(triangle.size())); Word(partGlb, 0x004e4942);
        partGlb += triangle;
        const auto glbPart = source / "StandBinary.glb";
        Write(glbPart, partGlb);
        checkSubtree(project / SaveModelNodes(glbPart, project, std::array<std::size_t, 1>{1}, visible, "Binary Stand").relativeModel);
        const std::array roots{std::size_t{1}, std::size_t{2}};
        const std::array visibleRoots{visible.front(), ModelSubtreeNode{2, visible.front().transform}};
        const auto savedModel = SaveModelNodes(part, project, roots, visibleRoots, "Display Stand");
        const auto loadedModel = LoadGltfScene(project / savedModel.relativeModel);
        Require(loadedModel.rootNodeIndices == std::vector<SceneNodeIndex>{1, 2} &&
            loadedModel.nodes[1].meshIndex && loadedModel.nodes[2].meshIndex,
            "Object export must preserve all visible roots.");
        Reject([&] { static_cast<void>(SaveModelNodes(part, project, std::array<std::size_t, 1>{2}, visible, "Failed Stand")); });
        Require(!fs::exists(project / "models/Failed Stand"), "Failed export left behind a copied model.");

        const auto invalid = source / "Bad.gltf";
        const auto badProject = temp / "untouched";
        fs::create_directories(badProject);
        for (const auto* uri : {"../outside.bin", "/absolute.bin", "https://example.com/a.bin",
            "C:/model.bin", "textures%2F..%2Foutside.bin", "bad%00name", "bad%Q0name",
            "textures/", "NUL.png", "bad.bin?query", "missing.bin", "bad\\name.bin"})
        {
            // Backslash needs JSON escaping; this fixture is intentionally invalid JSON too.
            Write(invalid, std::string{R"({"asset":{"version":"2.0"},"buffers":[{"uri":")"} + uri + R"("}]})");
            Reject([&] { (void)CopyModelIntoProject(invalid, badProject); });
            Require(fs::is_empty(badProject), "Invalid import must not touch destination.");
        }
        Write(source / "A.bin", "a");
        Write(source / "a.bin", "b");
        Write(invalid, R"({"asset":{"version":"2.0"},"buffers":[{"uri":"A.bin"},{"uri":"a.bin"}]})");
        Reject([&] { (void)PlanModelImport(invalid); });
        Write(invalid, R"({"asset":{"version":"2.0"},"extensions":{"EXT_example":{"uri":"other.bin"}}})");
        Reject([&] { (void)PlanModelImport(invalid); });

        std::error_code linkError;
        Write(temp / "outside.bin", "outside");
        fs::create_symlink(temp / "outside.bin", source / "escape.bin", linkError);
        if (!linkError)
        {
            Write(invalid, R"({"asset":{"version":"2.0"},"buffers":[{"uri":"escape.bin"}]})");
            Reject([&] { (void)PlanModelImport(invalid); });
        }
        else std::cout << "Symlink containment case skipped: " << linkError.message() << '\n';

        std::string chunk = R"({"asset":{"version":"2.0"}})";
        while (chunk.size() % 4 != 0) chunk += ' ';
        std::string glb;
        Word(glb, 0x46546c67); Word(glb, 2);
        Word(glb, static_cast<unsigned>(20 + chunk.size()));
        Word(glb, static_cast<unsigned>(chunk.size())); Word(glb, 0x4e4f534a);
        glb += chunk;
        const auto binary = source / "Embedded.GLB";
        Write(binary, glb);
        Require(PlanModelImport(binary).files.size() == 1, "Embedded GLB should collect only its model.");
        const auto binaryReference = CopyModelIntoProject(binary, project);
        Require(fs::file_size(project / binaryReference) == glb.size(), "GLB bytes changed.");
        glb.pop_back(); Write(binary, glb);
        Reject([&] { (void)PlanModelImport(binary); });

        // A GLB may also refer to external buffers/images.
        chunk = R"({"asset":{"version":"2.0"},"images":[{"uri":"textures/stone%20color.png"}]})";
        while (chunk.size() % 4 != 0) chunk += ' ';
        glb.clear(); Word(glb, 0x46546c67); Word(glb, 2);
        Word(glb, static_cast<unsigned>(20 + chunk.size()));
        Word(glb, static_cast<unsigned>(chunk.size())); Word(glb, 0x4e4f534a);
        glb += chunk; Write(binary, glb);
        Require(PlanModelImport(binary).files.size() == 2, "External GLB dependency omitted.");
        const auto externalBinary = CopyModelIntoProject(binary, project);
        Require(PlanModelImport(project / externalBinary).files.size() == 2, "GLB dependency copy failed.");

        const auto snapshot = CopyModelAssets(project / imported, project, ModelCopyMode::DetachedSnapshot);
        const auto reusedSnapshot = CopyModelAssets(project / imported, project, ModelCopyMode::DetachedSnapshot);
        Require(snapshot.createdDirectory && snapshot.relativeModel.parent_path().parent_path() == fs::path{"models/.detached"},
            "Detached snapshots live in the generated snapshot directory.");
        Require(!reusedSnapshot.createdDirectory && reusedSnapshot.relativeModel == snapshot.relativeModel,
            "Identical detached models share a stored snapshot.");
        Write(project / imported.parent_path() / "mesh.bin", "mesh changed");
        const auto changedSnapshot = CopyModelAssets(project / imported, project, ModelCopyMode::DetachedSnapshot);
        Require(changedSnapshot.createdDirectory && changedSnapshot.relativeModel != snapshot.relativeModel,
            "Changed dependencies create a different snapshot.");
        Require(fs::file_size(project / snapshot.relativeModel.parent_path() / "mesh.bin") == 4,
            "An earlier independent snapshot preserves its original dependency bytes.");
        Write(project / imported.parent_path() / "mesh.bin", "mesh");

        // A failed reservation preserves an unrelated file at that path.
        const auto blocked = temp / "blocked";
        fs::create_directories(blocked);
        Write(blocked / "models", "keep");
        Reject([&] { (void)CopyModelIntoProject(model, blocked); });
        Require(fs::file_size(blocked / "models") == 4, "Import overwrote a conflicting file.");

        const auto escapedRoot = temp / "escaped-root";
        const auto outside = temp / "outside-models";
        fs::create_directories(escapedRoot); fs::create_directories(outside);
        linkError.clear();
        fs::create_directory_symlink(outside, escapedRoot / "models", linkError);
        if (!linkError)
        {
            Reject([&] { (void)CopyModelIntoProject(model, escapedRoot); });
            Require(fs::is_empty(outside), "Import escaped the destination root.");
        }

        // Relocation must work without the original model directory.
        fs::remove_all(source);
        fs::rename(project, temp / "relocated");
        Require(PlanModelImport(temp / "relocated" / imported).files.size() == 3,
            "Copied project depends on the source directory.");
        fs::remove_all(temp);
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        std::error_code ignored;
        fs::remove_all(temp, ignored);
        return 1;
    }
}
