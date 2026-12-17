#include <ForgeSim/Assets/GltfLoader.hpp>

#include <algorithm>
#include <array>
#include <fstream>
#include <future>
#include <thread>
#include <cstddef>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#define CGLTF_IMPLEMENTATION
#include <cgltf.h>
#include <nlohmann/json.hpp>

#include <ForgeSim/Assets/ImageLoader.hpp>
#include <ForgeSim/Assets/MeshProcessing.hpp>

#include "DecodedImageCacheBudget.hpp"
#include "ImageDecodeQueue.hpp"
#include "ImageCacheChecksum.hpp"
#include "ImageCacheCodec.hpp"

namespace ForgeSim::Assets
{
	namespace
	{
        // This custom property applies only to the mesh attached to this node.
        [[nodiscard]] bool ReadDirectionalShadowCasting(
            const cgltf_node& node,
            const std::filesystem::path& path,
            std::size_t nodeIndex)
        {
            if (node.extras.data == nullptr)
                return true;

            const auto extras = nlohmann::json::parse(node.extras.data, nullptr, false);
            if (!extras.is_object())
                return true;

            const auto value = extras.find("forgesim_cast_directional_shadows");
            if (value == extras.end())
                return true;

            if (value->is_boolean())
                return value->get<bool>();

            // Blender can author this as an integer custom property.
            if (value->is_number_integer())
            {
                if (*value == 0) return false;
                if (*value == 1) return true;
            }

            throw std::runtime_error(
                "Invalid forgesim_cast_directional_shadows on glTF node " +
                std::to_string(nodeIndex) + ": expected a boolean or integer 0/1. " +
                path.string());
        }

		[[nodiscard]] bool UsesFloatComponents(
			const cgltf_accessor& accessor) noexcept
		{
			return accessor.component_type ==
				cgltf_component_type_r_32f;
		}

		[[nodiscard]] bool UsesSupportedNormalizedComponents(
			const cgltf_accessor& accessor) noexcept
		{
			switch (accessor.component_type)
			{
			case cgltf_component_type_r_32f:
				return !accessor.normalized;

			case cgltf_component_type_r_8u:
			case cgltf_component_type_r_16u:
				return accessor.normalized;

			default:
				return false;
			}
		}

		[[nodiscard]] std::string_view CgltfResultDescription(
			cgltf_result result) noexcept
		{
			switch (result)
			{
			case cgltf_result_success:
				return "success";

			case cgltf_result_data_too_short:
				return "data too short";

			case cgltf_result_unknown_format:
				return "unknown format";

			case cgltf_result_invalid_json:
				return "invalid JSON";

			case cgltf_result_invalid_gltf:
				return "invalid glTF";

			case cgltf_result_invalid_options:
				return "invalid options";

			case cgltf_result_file_not_found:
				return "file not found";

			case cgltf_result_io_error:
				return "I/O error";

			case cgltf_result_out_of_memory:
				return "out of memory";

			case cgltf_result_legacy_gltf:
				return "legacy glTF is unsupported";
			}

			return "unknown error";
		}

		[[noreturn]] void ThrowLoadError(
			const std::filesystem::path& path,
			std::string_view operation,
			cgltf_result result)
		{
			throw std::runtime_error(
				"Failed to " +
				std::string(operation) +
				" glTF file '" +
				path.string() +
				"': " +
				std::string(CgltfResultDescription(result)));
		}

        // Worker-local timers: aggregation happens only after every future joins.
        // Durations include waits in the measured operation, not CPU utilization.
        class ImageOperationTimer
        {
        public:
            ImageOperationTimer(double& milliseconds, bool enabled)
                : m_Result(milliseconds), m_Enabled(enabled)
            {
                if (enabled) m_Start = std::chrono::steady_clock::now();
            }
            ~ImageOperationTimer()
            {
                if (m_Enabled) m_Result += std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - m_Start).count();
            }
        private:
            double& m_Result;
            bool m_Enabled;
            std::chrono::steady_clock::time_point m_Start{};
        };

		class LoadStage
		{
		public:
			LoadStage(const GltfImportOptions* options, std::string_view name,
				std::optional<std::size_t> total = std::nullopt)
				: m_Options(options), m_Name(name), m_Total(total)
			{
				if (Enabled())
				{
					m_Start = m_LastReport = Clock::now();
					Report(GltfProgressPhase::Started, 0, m_Start);
				}
			}

			void Advance(std::size_t completed)
			{
				if (!Enabled() || completed == m_Total)
					return;

				const auto now = Clock::now();
				if (now - m_LastReport >= std::chrono::milliseconds{500})
				{
					m_LastReport = now;
					Report(GltfProgressPhase::Advanced, completed, now);
				}
			}

			void Finish(std::optional<GltfImageCacheStats> cacheStats = std::nullopt,
                std::optional<GltfImageLoadTimings> imageTimings = std::nullopt) const
			{
				if (Enabled())
					Report(GltfProgressPhase::Completed, m_Total.value_or(0), Clock::now(), cacheStats, imageTimings);
			}

		private:
			using Clock = std::chrono::steady_clock;

			bool Enabled() const { return m_Options && m_Options->onProgress; }

			void Report(GltfProgressPhase phase, std::size_t completed, Clock::time_point now,
				std::optional<GltfImageCacheStats> cacheStats = std::nullopt,
                std::optional<GltfImageLoadTimings> imageTimings = std::nullopt) const
			{
				m_Options->onProgress({m_Name, phase, completed, m_Total,
					std::chrono::duration_cast<std::chrono::milliseconds>(now - m_Start), cacheStats, imageTimings});
			}

			const GltfImportOptions* m_Options;
			std::string_view m_Name;
			std::optional<std::size_t> m_Total;
			Clock::time_point m_Start{};
			Clock::time_point m_LastReport{};
		};

		using GltfDataPointer =
			std::unique_ptr<
			cgltf_data,
			decltype(&cgltf_free)>;

		[[nodiscard]] GltfDataPointer LoadGltfDocument(
			const std::filesystem::path& path,
			const GltfImportOptions* progress = nullptr)
		{
			cgltf_options options{};
			cgltf_data* rawData = nullptr;

			const std::string pathString = path.string();

			LoadStage parse{progress, "Read and parse document"};
			const cgltf_result parseResult =
				cgltf_parse_file(
					&options,
					pathString.c_str(),
					&rawData);

			GltfDataPointer data{
				rawData,
				&cgltf_free
			};

			if (parseResult != cgltf_result_success)
			{
				ThrowLoadError(
					path,
					"parse",
					parseResult);
			}

			// Optional extensions may use their core glTF fallback, but required
			// extensions must never be silently interpreted as core materials.
			for (cgltf_size index = 0; index < data->extensions_required_count; ++index)
			{
				const std::string_view extension{ data->extensions_required[index] };
				if (extension != "KHR_texture_transform" && 
					extension != "KHR_materials_unlit")
				{
					throw std::runtime_error(
						"Unsupported required glTF extension '" + std::string{ extension } +
						"': " + path.string());
				}
			}

			parse.Finish();
			LoadStage buffers{progress, "Load buffers"};
			const cgltf_result bufferResult =
				cgltf_load_buffers(
					&options,
					data.get(),
					pathString.c_str());

			if (bufferResult != cgltf_result_success)
			{
				ThrowLoadError(
					path,
					"load buffers for",
					bufferResult);
			}

			buffers.Finish();
			LoadStage validation{progress, "Validate document"};
			const cgltf_result validationResult =
				cgltf_validate(data.get());

			if (validationResult != cgltf_result_success)
			{
				ThrowLoadError(
					path,
					"validate",
					validationResult);
			}

			if (data->animations_count != 0)
			{
				throw std::runtime_error(
					"Animated glTF assets are not currently supported: " +
					path.string());
			}

			if (data->skins_count != 0)
			{
				throw std::runtime_error(
					"Skinned glTF assets are not currently supported: " +
					path.string());
			}

			validation.Finish();
			return data;
		}

		[[nodiscard]] MeshData LoadPrimitiveGeometry(
			const cgltf_primitive& primitive,
			const std::filesystem::path& path,
			std::size_t meshIndex,
			std::size_t primitiveIndex)
		{
			if (primitive.targets_count != 0)
			{
				throw std::runtime_error(
					"glTF morph targets are not currently supported: " +
					path.string());
			}

			if (primitive.type != cgltf_primitive_type_triangles)
			{
				throw std::runtime_error(
					"glTF primitive is not composed of triangles: " +
					path.string());
			}

			const cgltf_accessor* positionAccessor = nullptr;
			const cgltf_accessor* normalAccessor = nullptr;
			const cgltf_accessor* textureCoordinateAccessor = nullptr;
			const cgltf_accessor* tangentAccessor = nullptr;
			const cgltf_accessor* colorAccessor = nullptr;

			for (cgltf_size attributeIndex = 0;
				attributeIndex < primitive.attributes_count;
				++attributeIndex)
			{
				const cgltf_attribute& attribute =
					primitive.attributes[attributeIndex];

				switch (attribute.type)
				{
				case cgltf_attribute_type_position:
					positionAccessor = attribute.data;
					break;

				case cgltf_attribute_type_normal:
					normalAccessor = attribute.data;
					break;

				case cgltf_attribute_type_texcoord:
					if (attribute.index == 0)
					{
						textureCoordinateAccessor = attribute.data;
					}
					break;

				case cgltf_attribute_type_tangent:
					tangentAccessor = attribute.data;
					break;

				case cgltf_attribute_type_color:
					if (attribute.index == 0)
					{
						colorAccessor = attribute.data;
					}
					break;

				default:
					break;
				}
			}

			if (positionAccessor == nullptr)
			{
				throw std::runtime_error(
					"glTF primitive has no POSITION attribute: " +
					path.string());
			}

			if (positionAccessor->type != cgltf_type_vec3)
			{
				throw std::runtime_error(
					"glTF POSITION attribute is not a three-component vector: " +
					path.string());
			}

			if (positionAccessor->count >
				std::numeric_limits<std::uint32_t>::max())
			{
				throw std::runtime_error(
					"glTF mesh contains too many vertices: " +
					path.string());
			}

			const cgltf_size vertexCount =
				positionAccessor->count;

			const auto validateOptionalAttribute =
				[vertexCount](
					const cgltf_accessor* accessor,
					cgltf_type expectedType,
					std::string_view attributeName)
				{
					if (accessor == nullptr)
					{
						return;
					}

					if (accessor->count != vertexCount)
					{
						throw std::runtime_error(
							std::string(attributeName) +
							" vertex count does not match POSITION.");
					}

					if (accessor->type != expectedType)
					{
						throw std::runtime_error(
							std::string(attributeName) +
							" has an unsupported element type.");
					}
				};

			validateOptionalAttribute(
				normalAccessor,
				cgltf_type_vec3,
				"NORMAL");

			validateOptionalAttribute(
				textureCoordinateAccessor,
				cgltf_type_vec2,
				"TEXCOORD_0");

			validateOptionalAttribute(
				tangentAccessor,
				cgltf_type_vec4,
				"TANGENT");

			if (colorAccessor != nullptr)
			{
				if (colorAccessor->count != positionAccessor->count)
				{
					throw std::runtime_error(
						"glTF COLOR_0 and POSITION counts do not match: " +
						path.string());
				}

				if (colorAccessor->type != cgltf_type_vec3 &&
					colorAccessor->type != cgltf_type_vec4)
				{
					throw std::runtime_error(
						"glTF COLOR_0 attribute must contain RGB or RGBA values: " +
						path.string());
				}
			}

			if (!UsesFloatComponents(*positionAccessor))
			{
				throw std::runtime_error(
					"POSITION must use floating-point components.");
			}

			if (normalAccessor != nullptr &&
				!UsesFloatComponents(*normalAccessor))
			{
				throw std::runtime_error(
					"NORMAL must use floating-point components.");
			}

			if (tangentAccessor != nullptr &&
				!UsesFloatComponents(*tangentAccessor))
			{
				throw std::runtime_error(
					"TANGENT must use floating-point components.");
			}

			if (textureCoordinateAccessor != nullptr &&
				!UsesSupportedNormalizedComponents(
					*textureCoordinateAccessor))
			{
				throw std::runtime_error(
					"TEXCOORD_0 must use floating-point or "
					"normalized unsigned integer components.");
			}

			if (colorAccessor != nullptr &&
				!UsesSupportedNormalizedComponents(*colorAccessor))
			{
				throw std::runtime_error(
					"COLOR_0 must use floating-point or "
					"normalized unsigned integer components.");
			}

			MeshData meshData;

			meshData.availableAttributes = {
				.normals = normalAccessor != nullptr,
				.textureCoordinates =
					textureCoordinateAccessor != nullptr,
				.tangents = tangentAccessor != nullptr,
				.colors = colorAccessor != nullptr
			};

			meshData.vertices.reserve(
				static_cast<std::size_t>(vertexCount));

			for (cgltf_size vertexIndex = 0;
				vertexIndex < vertexCount;
				++vertexIndex)
			{
				std::array<float, 3> position{};

				std::array<float, 3> normal{
					0.0f,
					0.0f,
					1.0f
				};

				std::array<float, 2> textureCoordinates{};

				std::array<float, 4> tangent{
					1.0f,
					0.0f,
					0.0f,
					1.0f
				};

				std::array<float, 4> color{
					1.0f,
					1.0f,
					1.0f,
					1.0f
				};

				if (!cgltf_accessor_read_float(
					positionAccessor,
					vertexIndex,
					position.data(),
					position.size()))
				{
					throw std::runtime_error(
						"Failed to read POSITION vertex attribute.");
				}

				if (normalAccessor != nullptr &&
					!cgltf_accessor_read_float(
						normalAccessor,
						vertexIndex,
						normal.data(),
						normal.size()))
				{
					throw std::runtime_error(
						"Failed to read NORMAL vertex attribute.");
				}

				if (textureCoordinateAccessor != nullptr &&
					!cgltf_accessor_read_float(
						textureCoordinateAccessor,
						vertexIndex,
						textureCoordinates.data(),
						textureCoordinates.size()))
				{
					throw std::runtime_error(
						"Failed to read TEXCOORD_0 vertex attribute.");
				}

				if (tangentAccessor != nullptr &&
					!cgltf_accessor_read_float(
						tangentAccessor,
						vertexIndex,
						tangent.data(),
						tangent.size()))
				{
					throw std::runtime_error(
						"Failed to read TANGENT vertex attribute.");
				}

				if (colorAccessor != nullptr &&
					!cgltf_accessor_read_float(
						colorAccessor,
						vertexIndex,
						color.data(),
						color.size()))
				{
					throw std::runtime_error(
						"Failed to read COLOR_0 vertex attribute.");
				}

				meshData.vertices.push_back(
					MeshVertex{
						.position = position,
						.normal = normal,
						.textureCoordinates =
							textureCoordinates,
						.tangent = tangent,
						.color = {
							color[0],
							color[1],
							color[2]
						}
					});
			}

			if (primitive.indices != nullptr)
			{
				const cgltf_accessor& indexAccessor =
					*primitive.indices;

				if (indexAccessor.type != cgltf_type_scalar)
				{
					throw std::runtime_error(
						"glTF index accessor is not scalar: " +
						path.string());
				}

				meshData.indices.reserve(indexAccessor.count);

				for (cgltf_size index = 0;
					index < indexAccessor.count;
					++index)
				{
					const cgltf_size vertexIndex =
						cgltf_accessor_read_index(
							&indexAccessor,
							index);

					if (vertexIndex >= meshData.vertices.size())
					{
						throw std::runtime_error(
							"glTF index references a nonexistent vertex: " +
							path.string());
					}

					meshData.indices.push_back(
						static_cast<std::uint32_t>(vertexIndex));
				}
			}
			else
			{
				meshData.indices.reserve(meshData.vertices.size());

				for (std::uint32_t vertexIndex = 0;
					vertexIndex < meshData.vertices.size();
					++vertexIndex)
				{
					meshData.indices.push_back(vertexIndex);
				}
			}

			if (meshData.indices.size() % 3 != 0)
			{
				throw std::runtime_error(
					"glTF triangle index count is not divisible by three: " +
					path.string());
			}

			const bool requiresTangents =
				primitive.material != nullptr &&
				primitive.material->normal_texture.texture != nullptr;

			try
			{
				GenerateMissingNormalsAndTangents(
					meshData,
					requiresTangents);
			}
			catch (const std::exception& exception)
			{
				throw std::runtime_error(
					"Failed to generate mesh attributes for glTF asset '" +
					path.string() +
					"', mesh " +
					std::to_string(meshIndex) +
					", primitive " +
					std::to_string(primitiveIndex) +
					": " +
					exception.what());
			}

			return meshData;
		}

		template<typename Element>
		[[nodiscard]] std::size_t FindReferencedIndex(
			const Element* reference,
			const Element* elements,
			cgltf_size elementCount,
			std::string_view referenceDescription,
			const std::filesystem::path& path)
		{
			for (cgltf_size index = 0;
				index < elementCount;
				++index)
			{
				if (reference == &elements[index])
				{
					return static_cast<std::size_t>(index);
				}
			}

			throw std::runtime_error(
				"glTF " +
				std::string{ referenceDescription } +
				" contains an invalid reference: " +
				path.string());
		}

		[[nodiscard]] cgltf_int EffectiveTextureCoordinateSet(
			const cgltf_texture_view& view) noexcept
		{
			return view.has_transform && view.transform.has_texcoord
				? view.transform.texcoord
				: view.texcoord;
		}

		[[nodiscard]] TextureTransform LoadTextureTransform(
			const cgltf_texture_view& view,
			const std::filesystem::path& path)
		{
			TextureTransform transform;
			if (view.has_transform)
			{
				transform.offset = { view.transform.offset[0], view.transform.offset[1] };
				transform.rotationRadians = view.transform.rotation;
				transform.scale = { view.transform.scale[0], view.transform.scale[1] };
			}

			if (!IsFiniteTextureTransform(transform))
			{
				throw std::runtime_error(
					"glTF KHR_texture_transform offset, rotation, and scale "
					"must contain finite values: " + path.string());
			}

			return transform;
		}

		[[nodiscard]] MaterialTextureReference
			LoadMaterialTextureReference(
				const cgltf_texture_view& textureView,
				const cgltf_data& data,
				const std::filesystem::path& path)
		{
			if (textureView.texture == nullptr)
			{
				throw std::runtime_error(
					"glTF material contains an empty texture reference: " +
					path.string());
			}

			const TextureTransform transform = LoadTextureTransform(textureView, path);
			const cgltf_int coordinateSet = EffectiveTextureCoordinateSet(textureView);
			if (coordinateSet < 0)
			{
				throw std::runtime_error(
					"glTF material contains a negative texture-coordinate set: " +
					path.string());
			}

			return MaterialTextureReference{
				.textureIndex =
					FindReferencedIndex(
						textureView.texture,
						data.textures,
						data.textures_count,
						"material texture",
						path),

				.textureCoordinateSet =
					static_cast<std::uint32_t>(
						coordinateSet),
				.transform = transform
			};
		}

		[[nodiscard]] AlphaMode ConvertAlphaMode(
			cgltf_alpha_mode alphaMode)
		{
			switch (alphaMode)
			{
			case cgltf_alpha_mode_opaque:
				return AlphaMode::Opaque;

			case cgltf_alpha_mode_mask:
				return AlphaMode::Mask;

			case cgltf_alpha_mode_blend:
				return AlphaMode::Blend;

			default:
				throw std::runtime_error(
					"glTF material contains an unsupported alpha mode.");
			}
		}

		[[nodiscard]] std::optional<DirectionalTransmissionData> ReadDirectionalTransmission(
			const cgltf_material& material,
			const std::filesystem::path& path)
		{
			if (!material.extras.data)
				return std::nullopt;

			const auto extras = nlohmann::json::parse(material.extras.data, nullptr, false);
			if (!extras.is_object())
				return std::nullopt;

			const auto value = extras.find("forgesim_directional_transmission");
			if (value == extras.end())
				return std::nullopt;

			const auto fail = [&](std::string_view reason)
			{
				throw std::runtime_error(
					"Invalid forgesim_directional_transmission on glTF material '" +
					std::string(material.name ? material.name : "<unnamed>") +
					"': " + std::string(reason) + " " + path.string());
			};

			if (!value->is_object())
				fail("Expected an object.");

			DirectionalTransmissionData result;
			const auto tint = value->find("tint");
			if (tint != value->end())
			{
				if (!tint->is_array() || tint->size() != result.tint.size())
					fail("Expected tint to contain three linear RGB values.");

				for (std::size_t i = 0; i < result.tint.size(); ++i)
				{
					if (!(*tint)[i].is_number())
						fail("Expected numeric tint components.");

					const double component = (*tint)[i].get<double>();
					if (!std::isfinite(component) || component < 0.0 || component > 1.0)
						fail("Tint components must be in [0, 1].");

					result.tint[i] = static_cast<float>(component);
				}
			}

			const auto useTexture = value->find("useBaseColorTexture");
			if (useTexture != value->end())
			{
				if (!useTexture->is_boolean())
					fail("Expected useBaseColorTexture to be a boolean.");

				result.useBaseColorTexture = useTexture->get<bool>();
			}

			return result;
		}

		[[nodiscard]] MaterialData LoadMaterial(
			const cgltf_material& sourceMaterial,
			const cgltf_data& data,
			const std::filesystem::path& path)
		{
			MaterialData material;
			material.directionalTransmission = ReadDirectionalTransmission(sourceMaterial, path);

			if (sourceMaterial.has_pbr_metallic_roughness)
			{
				const cgltf_pbr_metallic_roughness&
					sourceMetallicRoughness =
					sourceMaterial.pbr_metallic_roughness;

				for (std::size_t component = 0;
					component < 4;
					++component)
				{
					material.metallicRoughness
						.baseColorFactor[component] =
						sourceMetallicRoughness
						.base_color_factor[component];
				}

				material.metallicRoughness.metallicFactor =
					sourceMetallicRoughness.metallic_factor;

				material.metallicRoughness.roughnessFactor =
					sourceMetallicRoughness.roughness_factor;

				if (sourceMetallicRoughness
					.base_color_texture.texture != nullptr)
				{
					material.metallicRoughness.baseColorTexture =
						LoadMaterialTextureReference(
							sourceMetallicRoughness
							.base_color_texture,
							data,
							path);
				}

				if (sourceMetallicRoughness
					.metallic_roughness_texture.texture != nullptr)
				{
					material.metallicRoughness
						.metallicRoughnessTexture =
						LoadMaterialTextureReference(
							sourceMetallicRoughness
							.metallic_roughness_texture,
							data,
							path);
				}
			}

			if (sourceMaterial.normal_texture.texture != nullptr)
			{
				material.normalTexture =
					NormalTextureReference{
						.texture =
							LoadMaterialTextureReference(
								sourceMaterial.normal_texture,
								data,
								path),
						.scale =
							sourceMaterial.normal_texture.scale
				};
			}

			if (sourceMaterial.occlusion_texture.texture != nullptr)
			{
				material.occlusionTexture =
					OcclusionTextureReference{
						.texture =
							LoadMaterialTextureReference(
								sourceMaterial.occlusion_texture,
								data,
								path),
						.strength =
							sourceMaterial.occlusion_texture.scale
				};
			}

			for (std::size_t component = 0;
				component < 3;
				++component)
			{
				material.emissiveFactor[component] =
					sourceMaterial.emissive_factor[component];
			}

			if (sourceMaterial.emissive_texture.texture != nullptr)
			{
				material.emissiveTexture =
					LoadMaterialTextureReference(
						sourceMaterial.emissive_texture,
						data,
						path);
			}

			material.alphaMode =
				ConvertAlphaMode(sourceMaterial.alpha_mode);

			material.alphaCutoff =
				sourceMaterial.alpha_cutoff;

			material.doubleSided =
				sourceMaterial.double_sided;

			material.unlit =
				sourceMaterial.unlit != 0;

			return material;
		}

		// Copy the source material before filtering: shared source materials
		// must remain usable by primitives that do have primary UVs.
		[[nodiscard]] std::pair<cgltf_material, std::uint8_t>
			FilterPrimitiveTextures(
				const cgltf_material& source,
				bool hasPrimaryUvs,
				const std::filesystem::path& path,
				std::size_t meshIndex,
				std::size_t primitiveIndex,
				std::size_t materialIndex,
				const GltfImportOptions& options,
				std::string& recoveryDetails)
		{
			cgltf_material filtered = source;
			std::uint8_t skippedMask = 0;
			const std::array<std::pair<cgltf_texture_view*, const char*>, 5> usages{{
				{ &filtered.pbr_metallic_roughness.base_color_texture, "base color" },
				{ &filtered.pbr_metallic_roughness.metallic_roughness_texture, "metallic-roughness" },
				{ &filtered.normal_texture, "normal" },
				{ &filtered.occlusion_texture, "occlusion" },
				{ &filtered.emissive_texture, "emissive" }
			}};

			for (std::size_t index = 0; index < usages.size(); ++index)
			{
				auto& [view, usage] = usages[index];
				if (view->texture == nullptr)
				{
					continue;
				}

				// Invalid transform values are errors, even when this texture
				// would otherwise be skipped by the UV compatibility policy.
				static_cast<void>(LoadTextureTransform(*view, path));
				const cgltf_int coordinateSet = EffectiveTextureCoordinateSet(*view);
				const char* reason = nullptr;
				if (coordinateSet < 0)
				{
					reason = "negative texture-coordinate set";
				}
				else if (coordinateSet != 0)
				{
					reason = "only TEXCOORD_0 is currently supported";
				}
				else if (!hasPrimaryUvs)
				{
					reason = "primitive has no TEXCOORD_0";
				}

				if (reason == nullptr)
				{
					continue;
				}

				const bool recovering =
					options.texturePolicy == GltfTexturePolicy::StrictWithRecoveryDiagnostics;
				if (recovering || options.onWarning)
				{
					const std::string detail =
						"mesh " + std::to_string(meshIndex) +
						", primitive " + std::to_string(primitiveIndex) +
						", material " + std::to_string(materialIndex) +
						" ('" + (source.name != nullptr ? source.name : "unnamed") +
						"'): " + usage + " texture using TEXCOORD_" +
						std::to_string(coordinateSet) + ": " + reason;
					if (recovering)
						recoveryDetails += "\n" + detail;
					else
						options.onWarning("glTF texture fallback in '" + path.string() +
							"', " + detail + "; texture skipped, material factors retained.");
				}

				view->texture = nullptr;
				skippedMask |= static_cast<std::uint8_t>(1u << index);
			}

			return { filtered, skippedMask };
		}

		[[nodiscard]] std::optional<TextureFilter>
			ConvertTextureFilter(
				cgltf_filter_type filter)
		{
			switch (filter)
			{
			case cgltf_filter_type_undefined:
				return std::nullopt;

			case cgltf_filter_type_nearest:
				return TextureFilter::Nearest;

			case cgltf_filter_type_linear:
				return TextureFilter::Linear;

			case cgltf_filter_type_nearest_mipmap_nearest:
				return TextureFilter::NearestMipmapNearest;

			case cgltf_filter_type_linear_mipmap_nearest:
				return TextureFilter::LinearMipmapNearest;

			case cgltf_filter_type_nearest_mipmap_linear:
				return TextureFilter::NearestMipmapLinear;

			case cgltf_filter_type_linear_mipmap_linear:
				return TextureFilter::LinearMipmapLinear;
			}

			throw std::runtime_error(
				"glTF sampler contains an unsupported texture filter.");
		}

		[[nodiscard]] TextureWrap ConvertTextureWrap(
			cgltf_wrap_mode wrapMode)
		{
			switch (wrapMode)
			{
			case cgltf_wrap_mode_repeat:
				return TextureWrap::Repeat;

			case cgltf_wrap_mode_mirrored_repeat:
				return TextureWrap::MirroredRepeat;

			case cgltf_wrap_mode_clamp_to_edge:
				return TextureWrap::ClampToEdge;
			}

			throw std::runtime_error(
				"glTF sampler contains an unsupported texture wrap mode.");
		}

		[[nodiscard]] SamplerData LoadSampler(
			const cgltf_sampler& sourceSampler)
		{
			return SamplerData{
				.minificationFilter =
					ConvertTextureFilter(
						sourceSampler.min_filter),

				.magnificationFilter =
					ConvertTextureFilter(
						sourceSampler.mag_filter),

				.wrapU =
					ConvertTextureWrap(
						sourceSampler.wrap_s),

				.wrapV =
					ConvertTextureWrap(
						sourceSampler.wrap_t)
			};
		}

		[[nodiscard]] std::size_t Base64DecodedSize(
			std::string_view encodedData,
			const std::filesystem::path& path)
		{
			if (encodedData.empty() ||
				encodedData.size() % 4 != 0)
			{
				throw std::runtime_error(
					"glTF image contains malformed base64 data: " +
					path.string());
			}

			std::size_t decodedSize =
				encodedData.size() / 4 * 3;

			if (encodedData.ends_with("=="))
			{
				decodedSize -= 2;
			}
			else if (encodedData.ends_with("="))
			{
				decodedSize -= 1;
			}

			return decodedSize;
		}

		[[nodiscard]] ImageData LoadUriImage(
			const cgltf_image& sourceImage,
			const std::filesystem::path& gltfPath,
			std::string_view sourceName)
		{
			if (sourceImage.uri == nullptr)
			{
				throw std::runtime_error(
					"glTF URI image has no URI: " +
					gltfPath.string());
			}

			const std::string_view uri{
				sourceImage.uri
			};

			if (!uri.starts_with("data:"))
			{
				if (uri.find("://") !=
					std::string_view::npos)
				{
					throw std::runtime_error(
						"Remote glTF image URIs are not supported: " +
						std::string{ uri });
				}

				std::string decodedUri{
					uri
				};

				const cgltf_size decodedLength =
					cgltf_decode_uri(
						decodedUri.data());

				decodedUri.resize(
					static_cast<std::size_t>(
						decodedLength));

				return LoadImage(
					gltfPath.parent_path() /
					std::filesystem::path{
						decodedUri
					});
			}

			const std::size_t commaPosition =
				uri.find(',');

			if (commaPosition ==
				std::string_view::npos)
			{
				throw std::runtime_error(
					"glTF image contains a malformed data URI: " +
					gltfPath.string());
			}

			const std::string_view metadata =
				uri.substr(
					0,
					commaPosition);

			if (!metadata.ends_with(";base64"))
			{
				throw std::runtime_error(
					"Only base64 glTF image data URIs are supported: " +
					gltfPath.string());
			}

			const std::string_view base64Data =
				uri.substr(
					commaPosition + 1);

			const std::size_t decodedSize =
				Base64DecodedSize(
					base64Data,
					gltfPath);

			cgltf_options options{};

			options.memory.alloc_func =
				[](void*, cgltf_size size) -> void*
				{
					return std::malloc(size);
				};

			options.memory.free_func =
				[](void*, void* memory)
				{
					std::free(memory);
				};

			void* rawDecodedData = nullptr;

			const cgltf_result result =
				cgltf_load_buffer_base64(
					&options,
					decodedSize,
					base64Data.data(),
					&rawDecodedData);

			using DecodedDataPointer =
				std::unique_ptr<
				void,
				decltype(&std::free)>;

			DecodedDataPointer decodedData{
				rawDecodedData,
				&std::free
			};

			if (result != cgltf_result_success)
			{
				ThrowLoadError(
					gltfPath,
					"decode an embedded image from",
					result);
			}

			const auto* bytes =
				static_cast<const std::uint8_t*>(
					decodedData.get());

			return DecodeImage(
				std::span<const std::uint8_t>{
				bytes,
					decodedSize
			},
				sourceName);
		}

		[[nodiscard]] ImageData LoadGltfImage(
			const cgltf_image& sourceImage,
			const std::filesystem::path& gltfPath,
			std::size_t imageIndex)
		{
			const std::string sourceName =
				sourceImage.name != nullptr
				? std::string{ sourceImage.name }
				: gltfPath.string() +
				" image " +
				std::to_string(imageIndex);

			if (sourceImage.buffer_view != nullptr)
			{
				const std::uint8_t* encodedData =
					cgltf_buffer_view_data(
						sourceImage.buffer_view);

				const std::size_t encodedSize =
					static_cast<std::size_t>(
						sourceImage.buffer_view->size);

				if (encodedData == nullptr ||
					encodedSize == 0)
				{
					throw std::runtime_error(
						"glTF image buffer view contains no data: " +
						sourceName);
				}

				return DecodeImage(
					std::span<const std::uint8_t>{
					encodedData,
						encodedSize
				},
					sourceName);
			}

			if (sourceImage.uri != nullptr)
			{
				return LoadUriImage(
					sourceImage,
					gltfPath,
					sourceName);
			}

			throw std::runtime_error(
				"glTF image has neither a URI nor a buffer view: " +
				sourceName);
		}

		// Version this directory when the decoder or on-disk representation changes.
		// Keys depend on the encoded bytes, so re-exporting geometry alone can reuse images.
		constexpr std::uint64_t MaxCachedImageBytes = Detail::MaxDecodedCacheBytes;

		constexpr std::uint64_t FnvOffset = 14695981039346656037ull;

		std::uint64_t HashBytes(std::span<const std::uint8_t> bytes, std::uint64_t hash = FnvOffset)
		{
			for (const auto byte : bytes)
				hash = (hash ^ byte) * 1099511628211ull;
			return hash;
		}

        using ImageCacheHeader = Detail::ImageCacheHeader;

        std::optional<ImageData> ReadCachedImage(const std::filesystem::path& path,
            GltfImageLoadTimings* timing)
        {
            double ignored = 0;
            ImageCacheHeader header{};
            ImageData image;
            std::vector<std::uint8_t> stored;
            {
                const ImageOperationTimer timer{timing ? timing->cacheReadIoMs : ignored, timing != nullptr};
                std::ifstream input(path, std::ios::binary | std::ios::ate);
                if (!input) return std::nullopt;
                const auto fileSize = input.tellg();
                if (fileSize < 0) return std::nullopt;
                input.seekg(0);
                if (!Detail::ReadImageCacheHeader(input, header) ||
                    !Detail::ValidateImageCacheHeader(header, static_cast<std::uint64_t>(fileSize)))
                    return std::nullopt;
                image.width = static_cast<std::uint32_t>(header[0]);
                image.height = static_cast<std::uint32_t>(header[1]);
                image.channelCount = 4;
                // Raw entries read directly into the final allocation.
                auto& payload = header[5] == 0 ? image.pixels : stored;
                payload.resize(static_cast<std::size_t>(header[6]));
                if (!input.read(reinterpret_cast<char*>(payload.data()),
                    static_cast<std::streamsize>(payload.size()))) return std::nullopt;
            }
            if (header[5] == 1)
            {
                const ImageOperationTimer timer{timing ? timing->cacheDecompressionMs : ignored, timing != nullptr};
                if (!Detail::RestoreCachePixels(header, stored, image.pixels)) return std::nullopt;
            }
            {
                const ImageOperationTimer timer{timing ? timing->cacheReadChecksumMs : ignored, timing != nullptr};
                if (Detail::ImageCacheChecksum(image.pixels, image.width, image.height) != header[3]) return std::nullopt;
            }
            return image;
        }

		class DecodedImageCache
		{
		public:
			DecodedImageCache(const std::filesystem::path& root, std::uint64_t limit)
				: m_Budget(limit)
			{
				m_Stats.budgetBytes = limit;
				try
				{
					m_Directory = root / DecodedImageCacheDirectoryName;
					std::filesystem::create_directories(m_Directory);
					m_Lease.emplace(m_Directory / ".budget.lock");
					if (m_Lease->Acquired() && m_Budget.Scan(m_Directory))
					{
						m_Stats.bytesBefore = m_Budget.Size();
						m_Stats.available = m_Budget.MakeRoom();
					}
				}
				catch (const std::exception&)
				{
					// Cache initialization must not prevent a normal import.
				}
			}

			bool Available() const noexcept { return m_Stats.available; }

			std::filesystem::path PathFor(std::span<const std::uint8_t> encoded) const
			{
				return m_Directory / (std::to_string(HashBytes(encoded)) +
					"-" + std::to_string(encoded.size()));
			}

			std::optional<ImageData> Read(const std::filesystem::path& path, GltfImageLoadTimings* timing)
			{
                double ignored = 0;
				{
					std::unique_lock lock{m_Mutex, std::defer_lock};
                    {
                        const ImageOperationTimer timer{timing ? timing->cacheLockWaitMs : ignored, timing != nullptr};
                        lock.lock();
                    }
					if (!m_Budget.Contains(path))
					{
						++m_Stats.misses;
						return std::nullopt;
					}
				}

				// Eviction can race this read. A missing or incomplete read falls
				// back to decode; published entries are always complete.
				std::optional<ImageData> image;
				try
				{
					image = ReadCachedImage(path, timing);
				}
				catch (const std::exception&)
				{
				}
				std::unique_lock lock{m_Mutex, std::defer_lock};
                    {
                        const ImageOperationTimer timer{timing ? timing->cacheLockWaitMs : ignored, timing != nullptr};
                        lock.lock();
                    }
				if (image)
				{
					m_Budget.Touch(path);
					++m_Stats.hits;
				}
				else
					++m_Stats.misses;
				return image;
			}

			void Store(const std::filesystem::path& path, const ImageData& image, GltfImageLoadTimings* timing)
			{
                double ignored = 0;
                const bool tooLarge = image.pixels.size() > MaxCachedImageBytes;
                std::vector<std::uint8_t> encoded;
                if (!tooLarge)
                {
                    const ImageOperationTimer timer{timing ? timing->cacheCompressionMs : ignored, timing != nullptr};
                    encoded = Detail::CompressCachePixels(image.pixels);
                }
                const std::span<const std::uint8_t> payload = encoded.empty()
                    ? std::span<const std::uint8_t>{image.pixels} : std::span<const std::uint8_t>{encoded};
                const auto bytes = Detail::ImageCacheHeaderBytes + payload.size();
                const bool oversized = tooLarge || bytes > m_Stats.budgetBytes;
                std::uint64_t checksum = 0;
                if (!oversized)
                {
                    // Compression and checksum operate on immutable worker-owned
                    // pixels before locking staging, eviction and publication.
                    const ImageOperationTimer timer{timing ? timing->cacheWriteChecksumMs : ignored, timing != nullptr};
                    checksum = Detail::ImageCacheChecksum(image.pixels, image.width, image.height);
                }
				std::unique_lock lock{m_Mutex, std::defer_lock};
                    {
                        const ImageOperationTimer timer{timing ? timing->cacheLockWaitMs : ignored, timing != nullptr};
                        lock.lock();
                    }
				if (oversized)
				{
					++m_Stats.skippedWrites;
					return;
				}

				bool committed = false;
				bool ownsTemporary = false;
				std::filesystem::path temporary;
				try
				{
					temporary = path;
					temporary += ".pending";
					// The directory lease and mutex give this staging name one owner.
					const auto staging = std::filesystem::symlink_status(temporary);
					if (std::filesystem::exists(staging) ||
						(!m_Budget.Contains(path) &&
							std::filesystem::exists(std::filesystem::symlink_status(path))))
					{
						++m_Stats.skippedWrites;
						return;
					}
					ownsTemporary = true;
                    const ImageCacheHeader header{image.width, image.height, image.channelCount, checksum,
                        Detail::ImageCacheMagic, encoded.empty() ? 0ull : 1ull,
                        payload.size(), image.pixels.size()};
                    bool written = false;
                    {
                        const ImageOperationTimer timer{timing ? timing->cacheWriteIoMs : ignored, timing != nullptr};
                        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
                        if (output)
                        {
                            Detail::WriteImageCacheHeader(output, header);
                            output.write(reinterpret_cast<const char*>(payload.data()),
                                static_cast<std::streamsize>(payload.size()));
                            output.close();
                            written = static_cast<bool>(output);
                        }
                    }
                    if (written)
                    {
                        const ImageOperationTimer timer{timing ? timing->cachePublishMs : ignored, timing != nullptr};
                        committed = m_Budget.MakeRoom(path, bytes) && m_Budget.Commit(temporary, path, bytes);
                    }
				}
				catch (const std::exception&)
				{
					// The decoded image remains usable.
				}
				if (!committed)
				{
					++m_Stats.skippedWrites;
					std::error_code cleanupError;
					if (ownsTemporary)
						std::filesystem::remove(temporary, cleanupError);
				}
			}

			GltfImageCacheStats Finish() const
			{
				auto stats = m_Stats;
				stats.bytesAfter = m_Budget.Size();
				stats.evictions = m_Budget.Evictions();
				return stats;
			}

		private:
			std::filesystem::path m_Directory;
			std::optional<Detail::DecodedImageCacheLease> m_Lease;
			Detail::DecodedImageCacheBudget m_Budget;
			std::mutex m_Mutex;
			GltfImageCacheStats m_Stats;
		};
	} // EOF anonymous namespace

    HeightField LoadGltfHeightPng(const std::filesystem::path& path, std::size_t imageIndex, unsigned channel)
    {
        const auto data = LoadGltfDocument(path);
        if (imageIndex >= data->images_count) throw std::invalid_argument("Height image index no longer exists.");
        const auto& image = data->images[imageIndex];
        if (!image.buffer_view || !image.mime_type || std::string_view{image.mime_type} != "image/png")
            throw std::invalid_argument("Choose an embedded PNG, or browse to an external height PNG.");
        const auto* bytes = cgltf_buffer_view_data(image.buffer_view);
        if (!bytes) throw std::invalid_argument("Height image has no accessible buffer data.");
        return DecodeHeightPng({bytes, image.buffer_view->size}, channel,
            image.name ? std::string_view{image.name} : std::string_view{"embedded height"});
    }

	MeshData LoadGltfMesh(const std::filesystem::path& path)
	{
		const GltfDataPointer data =
			LoadGltfDocument(path);

		if (data->meshes_count == 0)
		{
			throw std::runtime_error(
				"glTF file contains no meshes: " +
				path.string());
		}

		if (data->meshes_count != 1)
		{
			throw std::runtime_error(
				"Expected exactly one mesh in glTF file: " +
				path.string());
		}

		const cgltf_mesh& sourceMesh =
			data->meshes[0];

		if (sourceMesh.primitives_count != 1)
		{
			throw std::runtime_error(
				"Expected exactly one primitive in glTF mesh: " +
				path.string());
		}

		return LoadPrimitiveGeometry(
			sourceMesh.primitives[0],
			path,
			0,
			0);
	}

	SceneAsset LoadGltfScene(
		const std::filesystem::path& path,
		const GltfImportOptions& options)
	{
		const GltfDataPointer data =
			LoadGltfDocument(path, &options);

        SceneAsset sceneAsset;
        // Hash bytes from the same parsed document and loaded buffers used for
        // import. JSON describes index bindings and each buffer has a declared size.
        auto revision = HashBytes({reinterpret_cast<const std::uint8_t*>(data->json), data->json_size});
        std::optional<std::uint64_t> bindingRevision;
        // Preserve array order. Only normalize formatting and fields that
        // cannot participate in node, material, image or geometry bindings.
        {
            using Json = nlohmann::json;
            std::vector<std::set<std::string>> keys;
            bool duplicateKey = false;
            const auto checkKeys = [&](int, Json::parse_event_t event, Json& value)
            {
                if (event == Json::parse_event_t::object_start) keys.emplace_back();
                if (event == Json::parse_event_t::key &&
                    !keys.back().insert(value.get_ref<const std::string&>()).second)
                    duplicateKey = true;
                if (event == Json::parse_event_t::object_end) keys.pop_back();
                return true;
            };
            auto canonical = Json::parse(data->json, data->json + data->json_size, checkKeys, false);
            // Different parsers can interpret repeated properties differently.
            if (!duplicateKey && canonical.is_object())
            {
                if (auto metadata = canonical.find("asset"); metadata != canonical.end() && metadata->is_object())
                {
                    metadata->erase("generator");
                    metadata->erase("copyright");
                }
                const auto text = canonical.dump();
                bindingRevision = HashBytes({reinterpret_cast<const std::uint8_t*>(text.data()), text.size()});
            }
        }
        for (cgltf_size index = 0; index < data->buffers_count; ++index)
        {
            const auto& buffer = data->buffers[index];
            if (!buffer.data && buffer.size != 0)
                throw std::runtime_error("glTF source buffer is unavailable: " + path.string());
            const std::span<const std::uint8_t> bytes{static_cast<const std::uint8_t*>(buffer.data), buffer.size};
            revision = HashBytes(bytes, revision);
            if (bindingRevision) *bindingRevision = HashBytes(bytes, *bindingRevision);
        }
        if (data->extras.data)
        {
            const auto extras = nlohmann::json::parse(data->extras.data,nullptr,false);
            if (extras.is_object() && extras.contains("forgeSimHeightBake"))
                sceneAsset.heightGeometryBaked = true;
        }

		if (data->scene != nullptr &&
			data->scene->name != nullptr)
		{
			sceneAsset.name =
				data->scene->name;
		}

		sceneAsset.materials.reserve(
			data->materials_count);

		// Strict retains authored material indices and existing validation.
		// Fallback creates only referenced variants, keyed by source material
		// and skipped usages, so invalid unused materials cannot reach the GPU.
		std::map<std::pair<std::size_t, std::uint8_t>, MaterialIndex>
			materialVariants;
		const auto loadAuthoredMaterials = [&]
		{
			for (cgltf_size materialIndex = 0;
				materialIndex < data->materials_count;
				++materialIndex)
			{
				sceneAsset.materials.push_back(
					LoadMaterial(
						data->materials[materialIndex],
						*data,
						path));
			}
		};
		if (options.texturePolicy == GltfTexturePolicy::Strict)
			loadAuthoredMaterials();

		sceneAsset.textureResources.images.reserve(
			data->images_count);

        sceneAsset.textureResources.imageSources.reserve(data->images_count);
        for (cgltf_size index = 0; index < data->images_count; ++index)
        {
            const auto& image = data->images[index];
            sceneAsset.textureResources.imageSources.push_back({image.name ? image.name : "Image " + std::to_string(index),
                image.buffer_view && image.mime_type && std::string_view{image.mime_type} == "image/png"});
        }

		LoadStage images{&options, "Load and decode images", data->images_count};
        const bool measureImages = static_cast<bool>(options.onProgress);
        GltfImageLoadTimings imageTimings;
        std::vector<GltfImageLoadTimings> perImage(data->images_count);
		std::optional<DecodedImageCache> cache;
        {
            const ImageOperationTimer timer{imageTimings.cacheSetupMs, measureImages};
            if (!options.imageCacheDirectory.empty() && data->file_type == cgltf_file_type_glb)
                cache.emplace(options.imageCacheDirectory, options.imageCacheBudgetBytes);
        }
        const auto decodeImage = [&](cgltf_size index)
        {
            auto& timing = perImage[index];
            const auto& source = data->images[index];
            const auto decode = [&]
            {
                const ImageOperationTimer timer{timing.decodeMs, measureImages};
                ++timing.decodedImages;
                return LoadGltfImage(source, path, index);
            };
            const auto* view = source.buffer_view;
            if (!cache || !cache->Available() || source.uri || !view || !view->buffer ||
                view->buffer != data->buffers || view->buffer->uri || view->size == 0)
                return decode();
            const auto* encoded = cgltf_buffer_view_data(view);
            if (!encoded) return decode();

            std::filesystem::path entry;
            try
            {
                {
                    const ImageOperationTimer timer{timing.cacheKeyMs, measureImages};
                    entry = cache->PathFor({encoded, view->size});
                }
                const ImageOperationTimer timer{timing.cacheReadMs, measureImages};
                if (auto cached = cache->Read(entry, measureImages ? &timing : nullptr)) return std::move(*cached);
            }
            catch (const std::exception&)
            {
                // Cache I/O must not prevent a normal import.
            }
            auto image = decode();
            if (!entry.empty())
            {
                const ImageOperationTimer timer{timing.cacheWriteMs, measureImages};
                cache->Store(entry, image, measureImages ? &timing : nullptr);
            }
            return image;
        };
		const auto appendImage = [&](ImageData image)
		{
			sceneAsset.textureResources.images.push_back(std::move(image));
			images.Advance(sceneAsset.textureResources.images.size());
		};
		const cgltf_size batchSize = options.parallelImageDecode
			? std::clamp(std::thread::hardware_concurrency(), 1u, 4u) : 1u;
        Detail::ProcessImagesInOrder(data->images_count, batchSize, decodeImage, appendImage);
		const auto cacheStats = cache ? std::optional{cache->Finish()} : std::nullopt;
		cache.reset();
        imageTimings.workerLimit = batchSize;
        for (const auto& timing : perImage)
        {
            imageTimings.cacheKeyMs += timing.cacheKeyMs;
            imageTimings.cacheReadMs += timing.cacheReadMs;
            imageTimings.decodeMs += timing.decodeMs;
            imageTimings.cacheWriteMs += timing.cacheWriteMs;
            imageTimings.cacheLockWaitMs += timing.cacheLockWaitMs;
            imageTimings.cacheReadIoMs += timing.cacheReadIoMs;
            imageTimings.cacheReadChecksumMs += timing.cacheReadChecksumMs;
            imageTimings.cacheWriteChecksumMs += timing.cacheWriteChecksumMs;
            imageTimings.cacheWriteIoMs += timing.cacheWriteIoMs;
            imageTimings.cachePublishMs += timing.cachePublishMs;
            imageTimings.cacheCompressionMs += timing.cacheCompressionMs;
            imageTimings.cacheDecompressionMs += timing.cacheDecompressionMs;
            imageTimings.decodedImages += timing.decodedImages;
        }
        images.Finish(cacheStats, measureImages ? std::optional{imageTimings} : std::nullopt);

		sceneAsset.textureResources.samplers.reserve(
			data->samplers_count);

		for (cgltf_size samplerIndex = 0;
			samplerIndex < data->samplers_count;
			++samplerIndex)
		{
			sceneAsset.textureResources.samplers.push_back(
				LoadSampler(
					data->samplers[samplerIndex]));
		}

		sceneAsset.textureResources.textures.reserve(
			data->textures_count);

		for (cgltf_size textureIndex = 0;
			textureIndex < data->textures_count;
			++textureIndex)
		{
			const cgltf_texture& sourceTexture =
				data->textures[textureIndex];

			if (sourceTexture.image == nullptr)
			{
				throw std::runtime_error(
					"glTF texture has no image source: " +
					path.string());
			}

			TextureData texture{
				.imageIndex =
					FindReferencedIndex(
						sourceTexture.image,
						data->images,
						data->images_count,
						"texture image",
						path),
				.samplerIndex = std::nullopt
			};

			if (sourceTexture.sampler != nullptr)
			{
				texture.samplerIndex =
					FindReferencedIndex(
						sourceTexture.sampler,
						data->samplers,
						data->samplers_count,
						"texture sampler",
						path);
			}

			sceneAsset.textureResources.textures.push_back(
				std::move(texture));
		}

		sceneAsset.meshes.reserve(
			data->meshes_count);

		LoadStage meshes{&options, "Process meshes", data->meshes_count};
		std::string recoveryDetails;
		for (cgltf_size meshIndex = 0;
			meshIndex < data->meshes_count;
			++meshIndex)
		{
			const cgltf_mesh& sourceMesh =
				data->meshes[meshIndex];

			SceneMeshData destinationMesh;

			if (sourceMesh.name != nullptr)
			{
				destinationMesh.name =
					sourceMesh.name;
			}

			destinationMesh.primitives.reserve(
				sourceMesh.primitives_count);

			for (cgltf_size primitiveIndex = 0;
				primitiveIndex <
				sourceMesh.primitives_count;
				++primitiveIndex)
			{
				const cgltf_primitive& sourcePrimitive =
					sourceMesh.primitives[primitiveIndex];

				MeshPrimitiveData destinationPrimitive{
					.geometry =
						LoadPrimitiveGeometry(
							sourcePrimitive,
							path,
							static_cast<std::size_t>(meshIndex),
							static_cast<std::size_t>(primitiveIndex)),
					.materialIndex =
						sourcePrimitive.material != nullptr
						? std::optional<MaterialIndex>{
							FindReferencedIndex(
								sourcePrimitive.material,
								data->materials,
								data->materials_count,
								"primitive material",
								path)
						}
						: std::nullopt
				};

				if (options.texturePolicy != GltfTexturePolicy::Strict &&
					destinationPrimitive.materialIndex)
				{
					const std::size_t sourceIndex =
						*destinationPrimitive.materialIndex;
					const auto [filteredMaterial, skippedMask] =
						FilterPrimitiveTextures(
							*sourcePrimitive.material,
							destinationPrimitive.geometry.availableAttributes.textureCoordinates,
							path,
							static_cast<std::size_t>(meshIndex),
							static_cast<std::size_t>(primitiveIndex),
							sourceIndex,
							options,
							recoveryDetails);
					if (options.texturePolicy == GltfTexturePolicy::SkipUnusableTextures)
					{
						const auto key = std::pair{ sourceIndex, skippedMask };
						const auto existing = materialVariants.find(key);
						if (existing != materialVariants.end())
						{
							destinationPrimitive.materialIndex = existing->second;
						}
						else
						{
							const MaterialIndex variantIndex = sceneAsset.materials.size();
							sceneAsset.materials.push_back(
								LoadMaterial(filteredMaterial, *data, path));
							materialVariants.emplace(key, variantIndex);
							destinationPrimitive.materialIndex = variantIndex;
						}
					}
				}

                // Displacement indices address the imported material table, which
                // can be remapped by texture fallback. Bind to that mapping too.
                const auto material = destinationPrimitive.materialIndex
                    ? static_cast<std::uint64_t>(*destinationPrimitive.materialIndex)
                    : std::numeric_limits<std::uint64_t>::max();
                std::array<std::uint8_t, 8> materialBytes{};
                for (std::size_t byte = 0; byte < materialBytes.size(); ++byte)
                    materialBytes[byte] = static_cast<std::uint8_t>(material >> (byte * 8));
                revision = HashBytes(materialBytes, revision);
                if (bindingRevision) *bindingRevision = HashBytes(materialBytes, *bindingRevision);

				destinationMesh.primitives.push_back(
					std::move(destinationPrimitive));
			}

			sceneAsset.meshes.push_back(
				std::move(destinationMesh));
			meshes.Advance(meshIndex + 1);
		}
		meshes.Finish();

		sceneAsset.nodes.reserve(
			data->nodes_count);

		for (cgltf_size nodeIndex = 0;
			nodeIndex < data->nodes_count;
			++nodeIndex)
		{
			const cgltf_node& sourceNode =
				data->nodes[nodeIndex];

			SceneNodeData destinationNode;
            destinationNode.castsDirectionalShadows =
                ReadDirectionalShadowCasting(sourceNode, path, nodeIndex);

			if (sourceNode.name != nullptr)
			{
				destinationNode.name =
					sourceNode.name;
			}

			if (sourceNode.has_translation)
			{
				for (std::size_t component = 0;
					component < 3;
					++component)
				{
					destinationNode.localTransform
						.translation[component] =
						sourceNode.translation[component];
				}
			}

			if (sourceNode.has_rotation)
			{
				for (std::size_t component = 0;
					component < 4;
					++component)
				{
					destinationNode.localTransform
						.rotation[component] =
						sourceNode.rotation[component];
				}
			}

			if (sourceNode.has_scale)
			{
				for (std::size_t component = 0;
					component < 3;
					++component)
				{
					destinationNode.localTransform
						.scale[component] =
						sourceNode.scale[component];
				}
			}

			if (sourceNode.has_matrix)
			{
				std::array<float, 16> matrix{};

				for (std::size_t component = 0;
					component < matrix.size();
					++component)
				{
					matrix[component] =
						sourceNode.matrix[component];
				}

				destinationNode.localTransform.matrix =
					matrix;
			}

			if (sourceNode.mesh != nullptr)
			{
				destinationNode.meshIndex =
					FindReferencedIndex(
						sourceNode.mesh,
						data->meshes,
						data->meshes_count,
						"node mesh",
						path);
			}

			destinationNode.childIndices.reserve(
				sourceNode.children_count);

			for (cgltf_size childIndex = 0;
				childIndex < sourceNode.children_count;
				++childIndex)
			{
				destinationNode.childIndices.push_back(
					FindReferencedIndex(
						sourceNode.children[childIndex],
						data->nodes,
						data->nodes_count,
						"node child",
						path));
			}

			sceneAsset.nodes.push_back(
				std::move(destinationNode));
		}

		if (data->scene != nullptr)
		{
			sceneAsset.rootNodeIndices.reserve(
				data->scene->nodes_count);

			for (cgltf_size rootIndex = 0;
				rootIndex < data->scene->nodes_count;
				++rootIndex)
			{
				sceneAsset.rootNodeIndices.push_back(
					FindReferencedIndex(
						data->scene->nodes[rootIndex],
						data->nodes,
						data->nodes_count,
						"scene root node",
						path));
			}
		}
		else
		{
			// A default scene is optional in glTF. Treat every
			// parentless node as a root when none is designated.
			for (cgltf_size nodeIndex = 0;
				nodeIndex < data->nodes_count;
				++nodeIndex)
			{
				if (data->nodes[nodeIndex].parent == nullptr)
				{
					sceneAsset.rootNodeIndices.push_back(
						static_cast<SceneNodeIndex>(
							nodeIndex));
				}
			}
		}

		if (!sceneAsset.textureResources.HasValidReferences())
		{
			throw std::runtime_error(
				"Loaded glTF texture resources contain "
				"invalid image or sampler references: " +
				path.string());
		}

        sceneAsset.sourceRevision = revision;
        sceneAsset.sourceBindingRevision = bindingRevision;
		if (options.texturePolicy == GltfTexturePolicy::StrictWithRecoveryDiagnostics)
		{
			if (!recoveryDetails.empty())
				throw GltfUnusableTextureCoordinates("Model: " + path.string() + "\n" + recoveryDetails);
			loadAuthoredMaterials();
		}
		return sceneAsset;
	}
}
