cmake_minimum_required(VERSION 3.24)

set(FORGESIM_VERSION_FILE "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${FORGESIM_VERSION_FILE}")
file(READ "${FORGESIM_VERSION_FILE}" FORGESIM_VERSION_STRING)
string(STRIP "${FORGESIM_VERSION_STRING}" FORGESIM_VERSION_STRING)

set(FORGESIM_VERSION_NUMBER_PART "(0|[1-9][0-9]*)")
set(FORGESIM_VERSION_PATTERN
    "^(${FORGESIM_VERSION_NUMBER_PART}\\.${FORGESIM_VERSION_NUMBER_PART}\\.${FORGESIM_VERSION_NUMBER_PART})(-([0-9A-Za-z-]+(\\.[0-9A-Za-z-]+)*))?$")
if(NOT FORGESIM_VERSION_STRING MATCHES "${FORGESIM_VERSION_PATTERN}")
    message(FATAL_ERROR "VERSION must contain a version such as 0.1.0-preview.15.")
endif()
set(FORGESIM_VERSION_BASE "${CMAKE_MATCH_1}")
set(FORGESIM_VERSION_PRERELEASE "${CMAKE_MATCH_6}")

project(
    ForgeSim
    VERSION "${FORGESIM_VERSION_BASE}"
    DESCRIPTION "A modular real-time simulation framework and editor"
    LANGUAGES C CXX
)

message(STATUS "ForgeSim version: ${FORGESIM_VERSION_STRING}")

# Prevent accidental in-source builds.
if (PROJECT_SOURCE_DIR STREQUAL PROJECT_BINARY_DIR)
message(
    FATAL_ERROR
    "In-source builds are not supported. "
    "Configure ForgeSim using a separate build directory."
)
endif()

# ---------------------------------------------------------------------------
# Project options
# ---------------------------------------------------------------------------

option(FORGESIM_BUILD_PLAYER "Build the standalone ForgeSim player" ON)
option(FORGESIM_BUILD_SANDBOX "Build the ForgeSim sandbox application" ON)
option(FORGESIM_BUILD_TESTS "Build ForgeSim tests" ON)
option(FORGESIM_WARNING_AS_ERRORS "Treat compiler warnings as errors" OFF)

# ---------------------------------------------------------------------------
# Global project configuration
# ---------------------------------------------------------------------------

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set_property(GLOBAL PROPERTY USE_FOLDERS ON)

list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")
include(CompilerWarnings)

# ---------------------------------------------------------------------------
# Dependencies
# ---------------------------------------------------------------------------

include (FetchContent)

# GLFW 

FetchContent_Declare(
    glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG 3.4
    GIT_SHALLOW TRUE
)

set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(glfw)

# GLAD

add_subdirectory(external/glad)

# GLM

FetchContent_Declare(
    glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG 1.0.3
    GIT_SHALLOW TRUE
)

set(GLM_BUILD_LIBRARY OFF CACHE BOOL "" FORCE)
set(GLM_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLM_BUILD_INSTALL OFF CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(glm)

# cgltf

FetchContent_Declare(
    cgltf
    GIT_REPOSITORY https://github.com/jkuhlmann/cgltf.git
    GIT_TAG v1.15
    GIT_SHALLOW TRUE
)

FetchContent_MakeAvailable(cgltf)

add_library(ForgeSimCgltf INTERFACE)

add_library(
    ForgeSim::Cgltf
    ALIAS
        ForgeSimCgltf
)

target_include_directories(
    ForgeSimCgltf
    SYSTEM
    INTERFACE
        "${cgltf_SOURCE_DIR}"
)

# Dear ImGui

FetchContent_Declare(
	imgui
	GIT_REPOSITORY https://github.com/ocornut/imgui.git
	GIT_TAG v1.92.9b-docking
	GIT_SHALLOW TRUE
)

FetchContent_MakeAvailable(imgui)

add_library(ForgeSimImGui STATIC)

add_library(
    ForgeSim::ImGui
    ALIAS
        ForgeSimImGui
)

target_sources(
    ForgeSimImGui
    PRIVATE
    	"${imgui_SOURCE_DIR}/imgui.cpp"
		"${imgui_SOURCE_DIR}/imgui_draw.cpp"
		"${imgui_SOURCE_DIR}/imgui_tables.cpp"
		"${imgui_SOURCE_DIR}/imgui_widgets.cpp"
		"${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp"
		"${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp"
        "${imgui_SOURCE_DIR}/imgui_demo.cpp"
)

target_include_directories(
    ForgeSimImGui
    SYSTEM
    PUBLIC
    	"${imgui_SOURCE_DIR}"
		"${imgui_SOURCE_DIR}/backends"
)

target_link_libraries(
	ForgeSimImGui
	PRIVATE
		glfw
)

target_compile_features(
	ForgeSimImGui
	PRIVATE
		cxx_std_20
)

target_compile_definitions(
	ForgeSimImGui
	PRIVATE
		GLFW_INCLUDE_NONE
)

set_target_properties(
	ForgeSimImGui
	PROPERTIES
		FOLDER "ThirdParty"
)

# ImGuizmo

if(FORGESIM_BUILD_SANDBOX)
    FetchContent_Declare(
        imguizmo
        GIT_REPOSITORY https://github.com/CedricGuillemet/ImGuizmo.git
        GIT_TAG 105e4fde45e4e74aae8973d98750820ef7aca7e2

        # Populate sources without running upstream's CMake project.
        SOURCE_SUBDIR forgesim-source-only
    )

    FetchContent_MakeAvailable(imguizmo)

    add_library(ForgeSimImGuizmo STATIC)

    add_library(
        ForgeSim::ImGuizmo
        ALIAS
            ForgeSimImGuizmo
    )

    target_sources(
        ForgeSimImGuizmo
        PRIVATE
            "${imguizmo_SOURCE_DIR}/src/ImGuizmo.cpp"
    )

    target_include_directories(
        ForgeSimImGuizmo
        SYSTEM
        PUBLIC
            "${imguizmo_SOURCE_DIR}/src"
    )

    target_link_libraries(
        ForgeSimImGuizmo
        PUBLIC
            ForgeSim::ImGui
    )

    target_compile_features(
        ForgeSimImGuizmo
        PRIVATE
            cxx_std_20
    )

    set_target_properties(
        ForgeSimImGuizmo
        PROPERTIES
            FOLDER "ThirdParty"
    )
endif()

# stb_image

FetchContent_Declare(
	stb
	GIT_REPOSITORY https://github.com/nothings/stb.git
	GIT_TAG 2c980bb59875b0d32144a71867fbdebb2f77cd20
)

FetchContent_MakeAvailable(stb)

add_library(ForgeSimStb INTERFACE)

target_include_directories(
	ForgeSimStb
	SYSTEM INTERFACE
		${stb_SOURCE_DIR}
)

# PNG inflate acceleration; retain the stb-only build for comparisons/fallback.
option(FORGESIM_ACCELERATE_PNG "Use libdeflate for PNG decompression" ON)
option(FORGESIM_BUILD_CACHE_BENCHMARK "Build the decoded-image cache compression benchmark" OFF)
if(FORGESIM_BUILD_CACHE_BENCHMARK AND NOT FORGESIM_ACCELERATE_PNG)
    message(FATAL_ERROR "The cache benchmark requires FORGESIM_ACCELERATE_PNG=ON.")
endif()
if(FORGESIM_ACCELERATE_PNG)
    set(LIBDEFLATE_BUILD_STATIC_LIB ON CACHE BOOL "" FORCE)
    set(LIBDEFLATE_BUILD_SHARED_LIB OFF CACHE BOOL "" FORCE)
    set(LIBDEFLATE_BUILD_GZIP OFF CACHE BOOL "" FORCE)
    set(LIBDEFLATE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(LIBDEFLATE_COMPRESSION_SUPPORT ${FORGESIM_BUILD_CACHE_BENCHMARK} CACHE BOOL "" FORCE)
    set(LIBDEFLATE_GZIP_SUPPORT ON CACHE BOOL "" FORCE) # Includes accelerated CRC32.
    FetchContent_Declare(libdeflate
        GIT_REPOSITORY https://github.com/ebiggers/libdeflate.git
        GIT_TAG c8c56a20f8f621e6a966b716b31f1dedab6a41e3 # v1.25
    )
    FetchContent_MakeAvailable(libdeflate)
    set_target_properties(libdeflate_static PROPERTIES FOLDER "ThirdParty")
endif()

# Shared, pinned LZ4 dependency for lossless decoded-image cache storage.
FetchContent_Declare(forgesim_lz4
    GIT_REPOSITORY https://github.com/lz4/lz4.git
    GIT_TAG ebb370ca83af193212df4dcbadcc5d87bc0de2f0 # v1.10.0
)
FetchContent_MakeAvailable(forgesim_lz4)
add_library(ForgeSimLz4 STATIC "${forgesim_lz4_SOURCE_DIR}/lib/lz4.c")
target_include_directories(ForgeSimLz4 SYSTEM PUBLIC "${forgesim_lz4_SOURCE_DIR}/lib")
set_target_properties(ForgeSimLz4 PROPERTIES FOLDER "ThirdParty")

# JSON

FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.12.0
    GIT_SHALLOW TRUE
)

set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
set(JSON_Install OFF CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(nlohmann_json)

# ---------------------------------------------------------------------------
# Engine modules
# ---------------------------------------------------------------------------

add_subdirectory(engine/core)
add_subdirectory(engine/Assets)
add_subdirectory(engine/Platform)
add_subdirectory(engine/Renderer)
add_subdirectory(engine/Editor)

# ---------------------------------------------------------------------------
# Applications
# ---------------------------------------------------------------------------

if(FORGESIM_BUILD_PLAYER OR FORGESIM_BUILD_SANDBOX)
    add_subdirectory(apps/SceneRuntime)
endif()

if(FORGESIM_BUILD_PLAYER)
    add_subdirectory(apps/Player)
endif()

if(FORGESIM_BUILD_SANDBOX)
    add_subdirectory(apps/Sandbox)
endif()

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------

if (FORGESIM_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# ---------------------------------------------------------------------------
# Packaging
# ---------------------------------------------------------------------------

if(FORGESIM_BUILD_SANDBOX AND WIN32)
    include("${PROJECT_SOURCE_DIR}/cmake/PackageSandbox.cmake")
endif()

# Opt-in technical prototype; excluded from application packaging.
option(FORGESIM_BUILD_DISPLACEMENT_PROTOTYPE "Build the CPU height displacement prototype" OFF)
if(FORGESIM_BUILD_DISPLACEMENT_PROTOTYPE)
    add_subdirectory(tools/displacement)
endif()

# Benchmark tool is opt-in and is not included in application packages.
if(FORGESIM_BUILD_CACHE_BENCHMARK)
    add_subdirectory(tools/cache-benchmark)
endif()
