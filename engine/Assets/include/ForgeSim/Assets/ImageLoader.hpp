#pragma once

#include <cstdint>
#include <filesystem>
#include <span>
#include <string_view>

#include <ForgeSim/Assets/TextureData.hpp>

namespace ForgeSim::Assets
{
	[[nodiscard]] ImageData LoadImage(
		const std::filesystem::path& path);

    // UI preview: max side 1..256; encoded input <=32 MiB and <=16M source pixels.
    // No enlargement. Returns filtered RGBA8 source values, without material shading.
    [[nodiscard]] ImageData LoadImageThumbnail(const std::filesystem::path& path,
        std::uint32_t maximumSide = 96);

	[[nodiscard]] ImageData DecodeImage(
		std::span<const std::uint8_t> encodedData,
		std::string_view sourceName = "<memory>");

	[[nodiscard]] HdrImageData LoadHdrImage(
		const std::filesystem::path& path);

	[[nodiscard]] HdrImageData DecodeHdrImage(
		std::span<const std::uint8_t> encodedData,
		std::string_view sourceName = "<memory>");
}