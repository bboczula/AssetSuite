#pragma warning (disable : 4251)

#include "AssetSuite.h"
#include "AssetSuiteContext.h"

#include "../runtime/AssetSuiteRuntime.h"
#include "../runtime/AssetSuiteRuntimeDiagnostics.h"
#include "../runtime/AssetSuiteRuntimeState.h"
#include "../wavefront/ModelLoader.h"
#include "../bmp/BmpDecoder.h"
#include "../png/PngDecoder.h"

#include <cstring>
#include <filesystem>
#include <new>

namespace
{
	constexpr AssetSuite::Version ASSET_SUITE_VERSION = {
		ASSETSUITE_VERSION_MAJOR, ASSETSUITE_VERSION_MINOR, ASSETSUITE_VERSION_PATCH, 0 };
	constexpr AssetSuite::ContextDesc DEFAULT_CONTEXT_DESC = { sizeof(AssetSuite::ContextDesc), 0 };

	AssetSuite::Result NormalizeContextDesc(const AssetSuite::ContextDesc* desc, AssetSuite::ContextDesc& normalizedDesc)
	{
		if (!desc)
		{
			normalizedDesc = DEFAULT_CONTEXT_DESC;
			return AssetSuite::Result::Success;
		}

		if (desc->structSize != sizeof(AssetSuite::ContextDesc))
		{
			return AssetSuite::Result::ErrorInvalidArgument;
		}

		if (desc->flags != 0)
		{
			return AssetSuite::Result::ErrorInvalidArgument;
		}

		normalizedDesc = *desc;
		return AssetSuite::Result::Success;
	}

	// Bytes per pixel for the formats CopyImagePixels can read and write, or
	// zero for formats it cannot convert.
	uint64_t PixelFormatByteSize(AssetSuite::PixelFormat format) noexcept
	{
		switch (format)
		{
		case AssetSuite::PixelFormat::RGB8:
			return 3;
		case AssetSuite::PixelFormat::RGBA8:
			return 4;
		default:
			return 0;
		}
	}

	// Floats per vertex for the attributes CopyMeshVertices can copy, or zero
	// for anything that is not exactly one of them.
	uint64_t MeshAttributeComponentCount(AssetSuite::MeshAttributeFlags attribute) noexcept
	{
		switch (attribute)
		{
		case AssetSuite::MeshAttributeFlags::Position:
		case AssetSuite::MeshAttributeFlags::Normal:
		case AssetSuite::MeshAttributeFlags::Tangent:
			return 3;
		case AssetSuite::MeshAttributeFlags::TexCoord:
			return 2;
		default:
			return 0;
		}
	}

	const std::vector<float>* MeshAttributeStream(
		const AssetSuite::MeshGeometry& geometry,
		AssetSuite::MeshAttributeFlags attribute) noexcept
	{
		switch (attribute)
		{
		case AssetSuite::MeshAttributeFlags::Position:
			return &geometry.positions;
		case AssetSuite::MeshAttributeFlags::Normal:
			return &geometry.normals;
		case AssetSuite::MeshAttributeFlags::Tangent:
			return &geometry.tangents;
		case AssetSuite::MeshAttributeFlags::TexCoord:
			return &geometry.texCoords;
		default:
			return nullptr;
		}
	}

	AssetSuite::Result MapFileLoadResult(AssetSuite::ErrorCode error)
	{
		switch (error)
		{
		case AssetSuite::ErrorCode::OK:
			return AssetSuite::Result::Success;
		case AssetSuite::ErrorCode::NonExistingFile:
			return AssetSuite::Result::ErrorFileNotFound;
		case AssetSuite::ErrorCode::IoFailure:
			return AssetSuite::Result::ErrorIoFailure;
		default:
			return AssetSuite::Result::ErrorUnknown;
		}
	}

	AssetSuite::ErrorCode LoadRuntimeFileToMemory(
		AssetSuite::Internal::RuntimeContext& runtime,
		const std::filesystem::path& filePath,
		bool isBinary,
		std::vector<uint8_t>& output)
	{
		return runtime.FileLoader().LoadToMemory(filePath, isBinary, output);
	}
}

AssetSuite::Result AssetSuite::GetVersion(Version* outVersion)
{
	if (!outVersion)
	{
		return Result::ErrorInvalidArgument;
	}

	*outVersion = ASSET_SUITE_VERSION;
	return Result::Success;
}

const char* AssetSuite::GetResultString(Result result)
{
	switch (result)
	{
	case Result::Success:
		return "Success";
	case Result::WarningUnsupportedChunk:
		return "Warning: unsupported chunk";
	case Result::ErrorInvalidArgument:
		return "Error: invalid argument";
	case Result::ErrorUnsupportedFormat:
		return "Error: unsupported format";
	case Result::ErrorFileNotFound:
		return "Error: file not found";
	case Result::ErrorDecodeFailed:
		return "Error: decode failed";
	case Result::ErrorOutputBufferTooSmall:
		return "Error: output buffer too small";
	case Result::ErrorOutOfMemory:
		return "Error: out of memory";
	case Result::ErrorInvalidContext:
		return "Error: invalid context";
	case Result::ErrorInvalidHandle:
		return "Error: invalid handle";
	case Result::ErrorIoFailure:
		return "Error: IO failure";
	case Result::ErrorMalformedData:
		return "Error: malformed data";
	case Result::ErrorNotFound:
		return "Error: not found";
	case Result::ErrorUnknown:
		return "Error: unknown";
	default:
		return "Unknown result";
	}
}

AssetSuite::Result AssetSuite::CreateContext(const ContextDesc* desc, ContextHandle* outContext)
{
	if (!outContext)
	{
		return Result::ErrorInvalidArgument;
	}

	if (*outContext)
	{
		return Result::ErrorInvalidArgument;
	}

	ContextDesc normalizedDesc = DEFAULT_CONTEXT_DESC;
	const Result validationResult = NormalizeContextDesc(desc, normalizedDesc);
	if (validationResult != Result::Success)
	{
		return validationResult;
	}

	return Internal::CreateContextHandle(normalizedDesc, outContext);
}

AssetSuite::Result AssetSuite::DestroyContext(ContextHandle* context)
{
	return Internal::DestroyContextHandle(context);
}

AssetSuite::Result AssetSuite::SetLoggingCallback(
	ContextHandle context,
	LoggingCallback callback,
	LogLevel minLevel,
	void* userData)
{
	if (!context)
	{
		return Result::ErrorInvalidContext;
	}

	context->Runtime().SetLoggingCallback(callback, minLevel, userData);
	return Result::Success;
}

AssetSuite::Result AssetSuite::LoadFile(ContextHandle context, const char* filePath, BlobHandle* outBlob)
{
	if (!context)
	{
		return Result::ErrorInvalidContext;
	}

	if (!filePath || !outBlob || *outBlob)
	{
		return Result::ErrorInvalidArgument;
	}

	std::vector<uint8_t> rawBytes;
	const ErrorCode loadResult = LoadRuntimeFileToMemory(context->Runtime(), filePath, true, rawBytes);
	const Result mappedResult = MapFileLoadResult(loadResult);
	if (mappedResult != Result::Success)
	{
		context->Runtime().EmitDiagnostic(
			loadResult,
			LogLevel::Error,
			Internal::Diagnostics::BlobLoadFailed);
		return mappedResult;
	}

	try
	{
		Internal::Blob blob(std::move(rawBytes), Internal::MakeBlobSourceMetadata(filePath));
		*outBlob = context->Runtime().BlobStorage().Create(std::move(blob));
	}
	catch (const std::bad_alloc&)
	{
		return Result::ErrorOutOfMemory;
	}
	catch (...)
	{
		return Result::ErrorUnknown;
	}

	return Result::Success;
}

AssetSuite::Result AssetSuite::DecodeImage(ContextHandle context, BlobHandle blob, ImageHandle* outImage)
{
	if (!context)
	{
		return Result::ErrorInvalidContext;
	}

	if (!blob)
	{
		return Result::ErrorInvalidHandle;
	}

	if (!outImage || *outImage)
	{
		return Result::ErrorInvalidArgument;
	}

	const Internal::Blob* storedBlob = context->Runtime().BlobStorage().Get(blob);
	if (!storedBlob)
	{
		return Result::ErrorInvalidHandle;
	}

	return context->Runtime().DecodeImageBlob(*storedBlob, outImage);
}

AssetSuite::Result AssetSuite::DecodeImageFromFile(ContextHandle context, const char* filePath, ImageHandle* outImage)
{
	if (!context)
	{
		return Result::ErrorInvalidContext;
	}

	if (!filePath || !outImage || *outImage)
	{
		return Result::ErrorInvalidArgument;
	}

	std::vector<uint8_t> rawBytes;
	const ErrorCode loadResult = LoadRuntimeFileToMemory(context->Runtime(), filePath, true, rawBytes);
	const Result mappedResult = MapFileLoadResult(loadResult);
	if (mappedResult != Result::Success)
	{
		context->Runtime().EmitDiagnostic(
			loadResult,
			LogLevel::Error,
			Internal::Diagnostics::ImageLoadFailed);
		return mappedResult;
	}

	try
	{
		Internal::Blob blob(std::move(rawBytes), Internal::MakeBlobSourceMetadata(filePath));
		// DecodeImageBlob owns probe/decode diagnostics so this wrapper does not duplicate them.
		return context->Runtime().DecodeImageBlob(blob, outImage);
	}
	catch (const std::bad_alloc&)
	{
		return Result::ErrorOutOfMemory;
	}
	catch (...)
	{
		return Result::ErrorUnknown;
	}
}

AssetSuite::Result AssetSuite::DecodeMesh(ContextHandle context, BlobHandle blob, MeshHandle* outMesh)
{
	if (!context)
	{
		return Result::ErrorInvalidContext;
	}

	if (!blob)
	{
		return Result::ErrorInvalidHandle;
	}

	if (!outMesh || *outMesh)
	{
		return Result::ErrorInvalidArgument;
	}

	const Internal::Blob* storedBlob = context->Runtime().BlobStorage().Get(blob);
	if (!storedBlob)
	{
		return Result::ErrorInvalidHandle;
	}

	return context->Runtime().DecodeMeshBlob(*storedBlob, outMesh);
}

AssetSuite::Result AssetSuite::DecodeMeshFromFile(ContextHandle context, const char* filePath, MeshHandle* outMesh)
{
	if (!context)
	{
		return Result::ErrorInvalidContext;
	}

	if (!filePath || !outMesh || *outMesh)
	{
		return Result::ErrorInvalidArgument;
	}

	std::vector<uint8_t> rawBytes;
	const ErrorCode loadResult = LoadRuntimeFileToMemory(context->Runtime(), filePath, true, rawBytes);
	const Result mappedResult = MapFileLoadResult(loadResult);
	if (mappedResult != Result::Success)
	{
		context->Runtime().EmitDiagnostic(
			loadResult,
			LogLevel::Error,
			Internal::Diagnostics::MeshLoadFailed);
		return mappedResult;
	}

	try
	{
		Internal::Blob blob(std::move(rawBytes), Internal::MakeBlobSourceMetadata(filePath));
		// DecodeMeshBlob owns probe/decode diagnostics so this wrapper does not duplicate them.
		return context->Runtime().DecodeMeshBlob(blob, outMesh);
	}
	catch (const std::bad_alloc&)
	{
		return Result::ErrorOutOfMemory;
	}
	catch (...)
	{
		return Result::ErrorUnknown;
	}
}

AssetSuite::Result AssetSuite::GetImageDesc(ContextHandle context, ImageHandle image, ImageDesc* outDesc)
{
	if (!context)
	{
		return Result::ErrorInvalidContext;
	}

	if (!outDesc)
	{
		return Result::ErrorInvalidArgument;
	}

	const AssetSuiteImage_t* storedImage = context->Runtime().ImageStorage().Get(image);
	if (!storedImage)
	{
		return Result::ErrorInvalidHandle;
	}

	*outDesc = storedImage->desc;
	return Result::Success;
}

AssetSuite::Result AssetSuite::GetMeshDesc(ContextHandle context, MeshHandle mesh, MeshDesc* outDesc)
{
	if (!context)
	{
		return Result::ErrorInvalidContext;
	}

	if (!outDesc)
	{
		return Result::ErrorInvalidArgument;
	}

	const AssetSuiteMesh_t* storedMesh = context->Runtime().MeshStorage().Get(mesh);
	if (!storedMesh)
	{
		return Result::ErrorInvalidHandle;
	}

	*outDesc = storedMesh->desc;
	return Result::Success;
}

AssetSuite::Result AssetSuite::CopyImagePixels(
	ContextHandle context,
	ImageHandle image,
	PixelFormat format,
	void* destination,
	uint64_t destinationSize,
	uint64_t* outByteCount)
{
	if (outByteCount)
	{
		*outByteCount = 0;
	}

	if (!context)
	{
		return Result::ErrorInvalidContext;
	}

	const AssetSuiteImage_t* storedImage = context->Runtime().ImageStorage().Get(image);
	if (!storedImage)
	{
		return Result::ErrorInvalidHandle;
	}

	const uint64_t destinationPixelSize = PixelFormatByteSize(format);
	if (destinationPixelSize == 0 || (!destination && destinationSize != 0))
	{
		return Result::ErrorInvalidArgument;
	}

	const uint64_t sourcePixelSize = PixelFormatByteSize(storedImage->desc.format);
	if (sourcePixelSize == 0)
	{
		return Result::ErrorUnsupportedFormat;
	}

	// Check the decoded bytes against the descriptor before touching them, so a
	// decoder that produced a short buffer can never cause an out-of-bounds read.
	const uint64_t pixelCount = static_cast<uint64_t>(storedImage->desc.width) * storedImage->desc.height;
	const uint64_t sourceByteSize = static_cast<uint64_t>(storedImage->bytes.size());
	if (sourceByteSize % sourcePixelSize != 0 || sourceByteSize / sourcePixelSize != pixelCount)
	{
		return Result::ErrorMalformedData;
	}

	// pixelCount is bounded by the size of a real allocation, so this cannot overflow.
	const uint64_t requiredSize = pixelCount * destinationPixelSize;
	if (destinationSize < requiredSize)
	{
		if (outByteCount)
		{
			*outByteCount = requiredSize;
		}

		return Result::ErrorOutputBufferTooSmall;
	}

	const uint8_t* source = storedImage->bytes.data();
	uint8_t* target = static_cast<uint8_t*>(destination);
	if (sourcePixelSize == destinationPixelSize)
	{
		if (requiredSize != 0)
		{
			std::memcpy(target, source, static_cast<size_t>(requiredSize));
		}
	}
	else
	{
		for (uint64_t pixel = 0; pixel < pixelCount; ++pixel)
		{
			const uint8_t* sourcePixel = source + pixel * sourcePixelSize;
			uint8_t* targetPixel = target + pixel * destinationPixelSize;
			targetPixel[0] = sourcePixel[0];
			targetPixel[1] = sourcePixel[1];
			targetPixel[2] = sourcePixel[2];
			if (destinationPixelSize == 4)
			{
				targetPixel[3] = 0xFF;
			}
		}
	}

	if (outByteCount)
	{
		*outByteCount = requiredSize;
	}

	return Result::Success;
}

AssetSuite::Result AssetSuite::FindMeshSubmesh(
	ContextHandle context,
	MeshHandle mesh,
	const char* name,
	uint32_t* outSubmeshIndex)
{
	if (!context)
	{
		return Result::ErrorInvalidContext;
	}

	const AssetSuiteMesh_t* storedMesh = context->Runtime().MeshStorage().Get(mesh);
	if (!storedMesh)
	{
		return Result::ErrorInvalidHandle;
	}

	if (!name || name[0] == '\0' || !outSubmeshIndex)
	{
		return Result::ErrorInvalidArgument;
	}

	const auto& submeshes = storedMesh->geometry.submeshes;
	for (size_t index = 0; index < submeshes.size(); ++index)
	{
		if (submeshes[index].hasName && submeshes[index].name == name)
		{
			*outSubmeshIndex = static_cast<uint32_t>(index);
			return Result::Success;
		}
	}

	return Result::ErrorNotFound;
}

AssetSuite::Result AssetSuite::GetMeshSubmeshName(
	ContextHandle context,
	MeshHandle mesh,
	uint32_t submeshIndex,
	char* destination,
	uint64_t destinationSize,
	uint64_t* outByteCount)
{
	if (outByteCount)
	{
		*outByteCount = 0;
	}

	if (!context)
	{
		return Result::ErrorInvalidContext;
	}

	const AssetSuiteMesh_t* storedMesh = context->Runtime().MeshStorage().Get(mesh);
	if (!storedMesh)
	{
		return Result::ErrorInvalidHandle;
	}

	if (submeshIndex >= storedMesh->desc.submeshCount || (!destination && destinationSize != 0))
	{
		return Result::ErrorInvalidArgument;
	}

	const auto& submeshes = storedMesh->geometry.submeshes;
	if (submeshes.size() != storedMesh->desc.submeshCount)
	{
		return Result::ErrorMalformedData;
	}

	const std::string& name = submeshes[submeshIndex].name;
	const uint64_t requiredSize = static_cast<uint64_t>(name.size()) + 1;
	if (destinationSize < requiredSize)
	{
		if (outByteCount)
		{
			*outByteCount = requiredSize;
		}

		return Result::ErrorOutputBufferTooSmall;
	}

	std::memcpy(destination, name.c_str(), static_cast<size_t>(requiredSize));
	if (outByteCount)
	{
		*outByteCount = requiredSize;
	}

	return Result::Success;
}

AssetSuite::Result AssetSuite::CopyMeshVertices(
	ContextHandle context,
	MeshHandle mesh,
	uint32_t submeshIndex,
	MeshAttributeFlags attribute,
	void* destination,
	uint64_t destinationSize,
	uint64_t* outByteCount)
{
	if (outByteCount)
	{
		*outByteCount = 0;
	}

	if (!context)
	{
		return Result::ErrorInvalidContext;
	}

	const AssetSuiteMesh_t* storedMesh = context->Runtime().MeshStorage().Get(mesh);
	if (!storedMesh)
	{
		return Result::ErrorInvalidHandle;
	}

	const uint64_t componentCount = MeshAttributeComponentCount(attribute);
	if (componentCount == 0 ||
		submeshIndex >= storedMesh->desc.submeshCount ||
		(!destination && destinationSize != 0))
	{
		return Result::ErrorInvalidArgument;
	}

	if ((storedMesh->desc.attributeFlags & static_cast<uint32_t>(attribute)) == 0)
	{
		return Result::ErrorUnsupportedFormat;
	}

	// Check the stored geometry against the descriptor before touching it, so
	// a decoder that produced inconsistent data can never cause an
	// out-of-bounds read.
	const MeshGeometry& geometry = storedMesh->geometry;
	const std::vector<float>* stream = MeshAttributeStream(geometry, attribute);
	if (!stream ||
		geometry.submeshes.size() != storedMesh->desc.submeshCount ||
		static_cast<uint64_t>(stream->size()) != static_cast<uint64_t>(storedMesh->desc.vertexCount) * componentCount)
	{
		return Result::ErrorMalformedData;
	}

	const MeshSubmeshRange& submesh = geometry.submeshes[submeshIndex];
	const uint64_t firstFloat = static_cast<uint64_t>(submesh.firstTriangle) * 3 * componentCount;
	const uint64_t floatCount = static_cast<uint64_t>(submesh.triangleCount) * 3 * componentCount;
	if (firstFloat > stream->size() || floatCount > stream->size() - firstFloat)
	{
		return Result::ErrorMalformedData;
	}

	const uint64_t requiredSize = floatCount * sizeof(float);
	if (destinationSize < requiredSize)
	{
		if (outByteCount)
		{
			*outByteCount = requiredSize;
		}

		return Result::ErrorOutputBufferTooSmall;
	}

	if (requiredSize != 0)
	{
		std::memcpy(destination, stream->data() + firstFloat, static_cast<size_t>(requiredSize));
	}

	if (outByteCount)
	{
		*outByteCount = requiredSize;
	}

	return Result::Success;
}

AssetSuite::Result AssetSuite::ReleaseImage(ContextHandle context, ImageHandle* image)
{
	if (!context)
	{
		return Result::ErrorInvalidContext;
	}

	return context->Runtime().ImageStorage().Release(image);
}

AssetSuite::Result AssetSuite::ReleaseMesh(ContextHandle context, MeshHandle* mesh)
{
	if (!context)
	{
		return Result::ErrorInvalidContext;
	}

	return context->Runtime().MeshStorage().Release(mesh);
}

AssetSuite::Result AssetSuite::ReleaseBlob(ContextHandle context, BlobHandle* blob)
{
	if (!context)
	{
		return Result::ErrorInvalidContext;
	}

	if (!blob || !*blob)
	{
		return Result::ErrorInvalidHandle;
	}

	return context->Runtime().BlobStorage().Release(blob);
}
