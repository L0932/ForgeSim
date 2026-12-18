#include "PlayerPackage.hpp"
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace fs = std::filesystem;

int main()
{
    const auto cwd = fs::current_path();
    const auto temp = cwd / ("PlayerTest-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    try
    {
        if (!fs::create_directory(temp)) throw std::runtime_error("Cannot create test directory");
        auto folder = temp / "Demo";
        fs::create_directories(folder / "levels");
        fs::create_directory(folder / "content");
        fs::create_directory(temp / "outside");
        std::ofstream(folder / "levels/start.json") << "{}";
        fs::current_path(temp / "outside");
        std::ofstream("ForgeSimPlayer.json") << "wrong working directory";

        const auto write = [&](const std::string& json)
        {
            std::ofstream(folder / "ForgeSimPlayer.json") << json;
        };
        const auto reject = [&](const std::string& expected)
        {
            try { (void)ForgeSim::LoadPlayerPackage(folder); }
            catch (const std::exception& e)
            {
                if (std::string(e.what()).find(expected) != std::string::npos) return;
                throw;
            }
            throw std::runtime_error("Accepted invalid " + expected);
        };
        reject("ForgeSimPlayer.json");
        write("{");
        reject("parse error");
        write(R"({"version":2})");
        reject("version");
        write(R"({"version":1,"startupScene":42})");
        reject("startupScene");
        for (const std::string path : {"", "../outside", "/absolute", "C:/file", "a/../b",
                                       "a\\\\b", "levels", "missing.json"})
        {
            write(R"({"version":1,"startupScene":")" + path + R"(","assetRoot":"."})");
            reject("startupScene");
        }
        for (const std::string path : {"../outside", "levels/start.json", "missing", "C:drive"})
        {
            write(R"({"version":1,"startupScene":"levels/start.json","assetRoot":")" + path + R"("})");
            reject("assetRoot");
        }

        write(R"({"version":1,"startupScene":"levels/start.json","assetRoot":"."})");
        if (ForgeSim::LoadPlayerPackage(folder).assetRoot != fs::canonical(folder))
            throw std::runtime_error("Incorrect package root");
        write(R"({"version":1,"startupScene":"levels/start.json","assetRoot":"content"})");
        const auto check = [&]
        {
            const auto package = ForgeSim::LoadPlayerPackage(folder);
            if (package.startupScene != fs::canonical(folder / "levels/start.json") ||
                package.assetRoot != fs::canonical(folder / "content"))
                throw std::runtime_error("Incorrect package paths");
        };
        check();
        fs::rename(folder, temp / "Moved demo");
        folder = temp / "Moved demo";
        check();
        fs::current_path(cwd);
        fs::remove_all(temp);
    }
    catch (const std::exception& e)
    {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
