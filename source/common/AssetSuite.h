#pragma once

#include <string>
#include <vector>
#include <Windows.h>

#include <AssetSuite/AssetSuite.h>

#include "ImageDescriptor.h"
#include "ImageDecoder.h"
#include "MeshDescriptor.h"
#include "MeshDecoder.h"

// Internal codec identifiers and error codes shared by the runtime and the
// codecs. The public SDK surface is in include/AssetSuite.

namespace AssetSuite
{
	// Forward Declarations
	class ModelLoader;
	class BmpDecoder;
	class PngDecoder;
	class PpmEncoder;
	class BypassEncoder;
	namespace Internal
	{
		struct RuntimeState;
	}

	enum class ImageDecoders
	{
		Auto,
		PNG,
		BMP,
		PPM,
		MaxDecoders
	};

	enum class MeshDecoders
	{
		Auto,
		WAVEFRONT,
		MaxDecoders
	};

	enum class ErrorCode
	{
		OK = 0,
		NonExistingFile = -1,
		FileTypeNotSupported = -2,
		ColorTypeNotSupported = -3,
		RawBufferIsEmpty = -4,
		DecodedBufferIsEmpty = -5,
		IoFailure = -6,
		Undefined = -1000
	};
}
