#include <ForgeSim/Assets/ModelAssetImport.hpp>
#include <ForgeSim/Assets/GltfLoader.hpp>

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

        const auto hierarchy = source / "Hierarchy.gltf";
        Write(hierarchy, R"({"asset":{"version":"2.0"},"nodes":[{"children":[1,2]},{},{}]})");
        const auto hierarchyCopy = CopyModelAssets(hierarchy, project, ModelCopyMode::IndependentCopy);
        const auto hierarchyPath = project / hierarchyCopy.relativeModel;
        const auto originalTree = LoadGltfScene(hierarchy);
        RemoveModelNodeFromCopy(hierarchyPath, 1, 0, originalTree.rootNodeIndices);
        const auto editedTree = LoadGltfScene(hierarchyPath);
        Require(editedTree.rootNodeIndices == originalTree.rootNodeIndices &&
            editedTree.nodes[0].childIndices == std::vector<std::size_t>{2} &&
            editedTree.nodes.size() == originalTree.nodes.size() &&
            editedTree.sourceRevision != originalTree.sourceRevision,
            "Deleting a child must preserve sibling indices and keep the orphan out of the active scene.");
        Require(LoadGltfScene(hierarchy).sourceRevision == originalTree.sourceRevision,
            "Structural edits must leave the original source unchanged.");

        chunk = R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":4}],"nodes":[{},{}],"scenes":[{"nodes":[0,1]}],"scene":0})";
        while (chunk.size() % 4 != 0) chunk += ' ';
        glb.clear(); Word(glb, 0x46546c67); Word(glb, 2);
        Word(glb, static_cast<unsigned>(32 + chunk.size()));
        Word(glb, static_cast<unsigned>(chunk.size())); Word(glb, 0x4e4f534a);
        glb += chunk; Word(glb, 4); Word(glb, 0x004e4942); glb += "data";
        const auto glbTree = source / "Tree.glb";
        Write(glbTree, glb);
        const auto glbTreeCopy = CopyModelAssets(glbTree, project, ModelCopyMode::IndependentCopy);
        const auto glbTreePath = project / glbTreeCopy.relativeModel;
        const auto glbBefore = LoadGltfScene(glbTreePath);
        RemoveModelNodeFromCopy(glbTreePath, 0, std::nullopt, glbBefore.rootNodeIndices);
        Require(LoadGltfScene(glbTreePath).rootNodeIndices == std::vector<std::size_t>{1},
            "Edited GLB must load with the remaining root and its original buffer chunk.");
        std::ifstream editedGlb(glbTreePath, std::ios::binary);
        editedGlb.seekg(-4, std::ios::end);
        std::string buffer(4, '\0');
        editedGlb.read(buffer.data(), 4);
        Require(buffer == "data", "GLB buffer bytes changed during a hierarchy edit.");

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
