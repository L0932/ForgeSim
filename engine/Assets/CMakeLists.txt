find_package(Threads REQUIRED)

add_library(ForgeSimAssets STATIC)

add_library(
	ForgeSim::Assets
	ALIAS
		ForgeSimAssets
)

target_sources(
	ForgeSimAssets
	PRIVATE
		src/GltfLoader.cpp
        src/ModelAssetImport.cpp
        src/ImageDecodeQueue.hpp
        src/ImageCacheChecksum.hpp
        src/ImageCacheCodec.hpp
        src/ImageCacheCodec.cpp
		src/ImageLoader.cpp
		src/MeshProcessing.cpp
        src/MeshDisplacement.cpp
        src/HeightImage.cpp
		src/TextureTransform.cpp
	PUBLIC
		FILE_SET HEADERS
		BASE_DIRS include
		FILES
			include/ForgeSim/Assets/GltfLoader.hpp
            include/ForgeSim/Assets/ModelAssetImport.hpp
			include/ForgeSim/Assets/ImageLoader.hpp
			include/ForgeSim/Assets/MaterialData.hpp
			include/ForgeSim/Assets/MeshData.hpp
			include/ForgeSim/Assets/MeshProcessing.hpp
            include/ForgeSim/Assets/MeshDisplacement.hpp
			include/ForgeSim/Assets/TextureData.hpp
			include/ForgeSim/Assets/TextureTransform.hpp
)

target_link_libraries(
	ForgeSimAssets
	PRIVATE
		Threads::Threads
        ForgeSimLz4
		ForgeSimStb
		ForgeSim::Cgltf
		nlohmann_json::nlohmann_json
		glm::glm-header-only
)

target_compile_features(
	ForgeSimAssets
	PUBLIC
		cxx_std_20
)

FORGESIM_SET_PROJECT_WARNINGS(ForgeSimAssets)

set_target_properties(
	ForgeSimAssets
	PROPERTIES
		FOLDER "ForgeSim/Assets"
)

if(FORGESIM_ACCELERATE_PNG)
    target_link_libraries(ForgeSimAssets PRIVATE libdeflate::libdeflate_static)
    target_compile_definitions(ForgeSimAssets PRIVATE FORGESIM_ACCELERATE_PNG=1)
endif()
