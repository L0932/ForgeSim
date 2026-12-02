#pragma once

#include <array>
#include <cstdint>
#include <stdexcept>

namespace ForgeSim::Sandbox
{
    struct EnvironmentBackgroundQuality
    {
        static constexpr std::uint32_t DefaultFaceSize = 2048;
        static constexpr std::uint32_t LightingFaceSize = 512;
        static constexpr std::uint32_t DiffuseFaceSize = 32;
        static constexpr std::uint32_t SpecularFaceSize = 128;
        static constexpr std::uint32_t SpecularMipLevels = 5;
        static constexpr std::array<std::uint32_t, 3> SupportedFaceSizes{512, 1024, 2048};

        [[nodiscard]] static constexpr bool Supported(std::uint32_t size) noexcept
        {
            for (const auto supported : SupportedFaceSizes) if (size == supported) return true;
            return false;
        }
        static void Validate(std::uint32_t size)
        {
            if (!Supported(size)) throw std::invalid_argument("Background resolution must be 512, 1024 or 2048 pixels per face.");
        }
        // Six RGB16F faces, including the complete mip chain. Actual driver
        // allocations may use additional padding. Excludes source HDR and IBL.
        [[nodiscard]] static std::uint64_t TexelBytes(std::uint32_t size)
        {
            Validate(size);
            std::uint64_t bytes = 0;
            for (auto side = size; side != 0; side /= 2)
                bytes += static_cast<std::uint64_t>(side) * side * 6 * 6;
            return bytes;
        }
    };
}
