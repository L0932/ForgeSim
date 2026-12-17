#pragma once
#include <ForgeSim/Assets/MeshDisplacement.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <functional>
#include <stdexcept>
#include <string_view>

#include <ForgeSim/Assets/MeshData.hpp>
#include <ForgeSim/Assets/SceneAsset.hpp>

namespace ForgeSim::Assets
{
	enum class GltfTexturePolicy
	{
		Strict,
		SkipUnusableTextures,
		StrictWithRecoveryDiagnostics
	};

	// The editor can retry these UV compatibility failures with the existing
	// SkipUnusableTextures policy. Other load errors remain ordinary errors.
	class GltfUnusableTextureCoordinates final : public std::runtime_error
	{
	public:
		using std::runtime_error::runtime_error;
	};

	enum class GltfProgressPhase { Started, Advanced, Completed };

	inline constexpr char DecodedImageCacheDirectoryName[] = "decoded-images-v3";

	inline constexpr std::uint64_t ImageCacheMiB = 1024ull * 1024;
	inline constexpr std::uint64_t DefaultImageCacheBudgetMiB = 4096;

	struct GltfImageCacheStats
	{
		std::uint64_t budgetBytes = 0;
		std::uint64_t bytesBefore = 0;
		std::uint64_t bytesAfter = 0;
		std::size_t hits = 0;
		std::size_t misses = 0;
		std::size_t evictions = 0;
		std::size_t skippedWrites = 0;
		bool available = false;
	};

    // Per-operation worker sums can overlap when decoding is parallel.
    // Cache setup is a separate serial interval. Neither is a GPU/CPU usage counter.
    struct GltfImageLoadTimings
    {
        double cacheSetupMs = 0;
        double cacheKeyMs = 0;
        double cacheReadMs = 0;
        double decodeMs = 0;
        double cacheWriteMs = 0;
        double cacheLockWaitMs = 0;
        double cacheReadIoMs = 0;
        double cacheReadChecksumMs = 0;
        double cacheWriteChecksumMs = 0;
        double cacheWriteIoMs = 0;
        double cachePublishMs = 0;
        double cacheCompressionMs = 0;
        double cacheDecompressionMs = 0;
        std::size_t decodedImages = 0;
        std::size_t workerLimit = 1;
    };

	struct GltfLoadProgress
	{
		std::string_view stage;
		GltfProgressPhase phase;
		std::size_t completed;
		std::optional<std::size_t> total;
		std::chrono::milliseconds elapsed;
		std::optional<GltfImageCacheStats> imageCache = std::nullopt;
        std::optional<GltfImageLoadTimings> imageTimings = std::nullopt;
	};

	struct GltfImportOptions
	{
		GltfTexturePolicy texturePolicy = GltfTexturePolicy::Strict;

		// Called synchronously for each skipped primitive texture usage.
		// The message is valid only for the duration of the callback.
		std::function<void(std::string_view)> onWarning;

		// Optional synchronous observer. A stage starts before any of its work.
		std::function<void(const GltfLoadProgress&)> onProgress;

		// Decode independent images concurrently while the scene load remains synchronous.
		bool parallelImageDecode = false;

		// Optional persistent cache for decoded images embedded in GLBs.
		std::filesystem::path imageCacheDirectory;
		std::uint64_t imageCacheBudgetBytes = DefaultImageCacheBudgetMiB * ImageCacheMiB;
	};

	// Strict preserves the existing import behavior. The opt-in fallback
	// retains material factors and skips texture usages that cannot use
	// the primitive's primary UVs. It neither repairs nor generates UVs.
	[[nodiscard]] SceneAsset LoadGltfScene(
		const std::filesystem::path& path,
		const GltfImportOptions& options = {});

	// Decode native 8/16-bit embedded PNG samples independently of the color texture cache.
    [[nodiscard]] HeightField LoadGltfHeightPng(const std::filesystem::path& path,
        std::size_t imageIndex, unsigned channel = 0);

	// Convenience loader for assets containing exactly one
	// mesh with exactly one primitive.
	[[nodiscard]] MeshData LoadGltfMesh(
		const std::filesystem::path& path);
}
