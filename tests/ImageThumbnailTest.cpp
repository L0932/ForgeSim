#include <ForgeSim/Assets/ImageLoader.hpp>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
namespace fs = std::filesystem;
namespace
{
    void Require(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
    template<class Function> void Reject(Function function, const char* message)
    {
        bool failed = false;
        try { function(); } catch (const std::exception&) { failed = true; }
        Require(failed, message);
    }
    struct TemporaryDirectory
    {
        fs::path path = fs::temp_directory_path() / ("ForgeSimThumb-" +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        TemporaryDirectory() { fs::create_directories(path); }
        ~TemporaryDirectory() { std::error_code error; fs::remove_all(path, error); }
    };
}
int main()
{
    try
    {
        TemporaryDirectory temp;
        const auto imagePath = temp.path / fs::path{u8"preview-\u77f3.ppm"};
        {
            std::ofstream file(imagePath, std::ios::binary);
            file << "P6\n2 2\n255\n";
            const unsigned char pixels[]{255,0,0, 0,255,0, 0,0,255, 255,255,255};
            file.write(reinterpret_cast<const char*>(pixels), sizeof(pixels));
        }
        const auto native = ForgeSim::Assets::LoadImageThumbnail(imagePath);
        Require(native.width == 2 && native.height == 2 && native.channelCount == 4 && native.pixels[0] == 255,
            "Preview must preserve small images and orientation without enlargement");
        const auto reduced = ForgeSim::Assets::LoadImageThumbnail(imagePath, 1);
        Require(reduced.width == 1 && reduced.height == 1 && reduced.pixels[0] == 127 &&
            reduced.pixels[1] == 127 && reduced.pixels[2] == 127 && reduced.pixels[3] == 255,
            "Thumbnail must average source texels");
        const auto alphaPath = temp.path / "alpha.png";
        const unsigned char alphaPng[]{137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,2,0,0,0,1,8,6,0,0,0,244,34,127,138,0,0,0,15,73,68,65,84,120,156,99,248,207,192,240,31,8,25,0,15,249,2,254,45,71,129,244,0,0,0,0,73,69,78,68,174,66,96,130};
        {
            std::ofstream file(alphaPath, std::ios::binary);
            file.write(reinterpret_cast<const char*>(alphaPng), sizeof(alphaPng));
        }
        const auto alpha = ForgeSim::Assets::LoadImageThumbnail(alphaPath, 1);
        Require(alpha.pixels[0] == 255 && alpha.pixels[1] == 0 && alpha.pixels[2] == 0 && alpha.pixels[3] == 127,
            "Transparent RGB must not bleed into thumbnail edges");
        const auto thinPath = temp.path / "thin.ppm";
        {
            std::ofstream file(thinPath, std::ios::binary); file << "P6\n1 256\n255\n";
            const std::string pixels(256 * 3, static_cast<char>(80)); file.write(pixels.data(), pixels.size());
        }
        const auto thin = ForgeSim::Assets::LoadImageThumbnail(thinPath, 32);
        Require(thin.width == 1 && thin.height == 32 && thin.pixels[0] == 80,
            "Narrow image aspect/size handling failed");
        Reject([&]{static_cast<void>(ForgeSim::Assets::LoadImageThumbnail(imagePath, 0));}, "Zero thumbnail size accepted");
        Reject([&]{static_cast<void>(ForgeSim::Assets::LoadImageThumbnail(imagePath, 257));}, "Oversized thumbnail accepted");
        Reject([&]{static_cast<void>(ForgeSim::Assets::LoadImageThumbnail(temp.path / "missing.png"));}, "Missing file accepted");
        const auto huge = temp.path / "huge.ppm";
        std::ofstream(huge, std::ios::binary) << "P6\n8192 4096\n255\n";
        Reject([&]{static_cast<void>(ForgeSim::Assets::LoadImageThumbnail(huge));}, "Source pixel limit not checked before decode");
        fs::resize_file(huge, 32u * 1024u * 1024u + 1);
        Reject([&]{static_cast<void>(ForgeSim::Assets::LoadImageThumbnail(huge));}, "Encoded file limit ignored");
        std::cout << "Thumbnail filtering, dimensions, UTF-8 paths and input bounds passed\n";
        return 0;
    }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
