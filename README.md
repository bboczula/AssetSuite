# AssetSuite

## Overview

AssetSuite is a C++ asset loading SDK for image and mesh data. The 2.0 SDK surface is designed as a small public boundary for engine and tool integration: consumers include stable public headers, receive SDK result codes, and exchange plain descriptor structs and opaque handles instead of internal implementation classes.

## Public SDK Surface

External consumers should include the 2.0 public header from the installed include root:

```cpp
#include <AssetSuite/AssetSuite.h>
```

The public headers are provided under `include/AssetSuite`; a build copies them to `bin/<Config>/inc/AssetSuite` and the SDK package has them in `include/AssetSuite`. They define:

- `AssetSuite::Result` and `AssetSuite::Version`
- `ASSETSUITE_VERSION_MAJOR`, `ASSETSUITE_VERSION_MINOR`, `ASSETSUITE_VERSION_PATCH`, `ASSETSUITE_VERSION_STRING` and `ASSETSUITE_VERSION` in `AssetSuiteVersion.h`
- `AssetSuite::GetVersion` and `AssetSuite::GetResultString`
- `AssetSuite::LogLevel`, `AssetSuite::LoggingCallback`, and `AssetSuite::SetLoggingCallback`
- file and blob decode entry points for image and mesh assets
- opaque handle types such as `AssetSuite::ContextHandle`, `AssetSuite::BlobHandle`, `AssetSuite::ImageHandle`, and `AssetSuite::MeshHandle`
- plain descriptor structs such as `AssetSuite::ContextDesc`, `AssetSuite::BlobDesc`, `AssetSuite::ImageDesc`, and `AssetSuite::MeshDesc`
- SDK enums such as `AssetSuite::AssetFormat`, `AssetSuite::PixelFormat`, and `AssetSuite::MeshAttributeFlags`

Public headers do not require `Windows.h`, STL containers, filesystem path types, or internal implementation classes.

## Context Lifecycle Contract

The 2.0 runtime is entered through an opaque `AssetSuite::ContextHandle`.
Context ownership belongs to the caller after successful creation and must be
released with `AssetSuite::DestroyContext`.

`AssetSuite::CreateContext(nullptr, &context)` is valid and creates a context
with default settings. A non-null `AssetSuite::ContextDesc` must use
`structSize == sizeof(AssetSuite::ContextDesc)` and `flags == 0`. Smaller,
larger, or otherwise mismatched descriptor sizes are rejected with
`AssetSuite::Result::ErrorInvalidArgument` for now. Unknown context flag bits are
also rejected with `AssetSuite::Result::ErrorInvalidArgument`.
The output handle passed to `AssetSuite::CreateContext` must point to a null
handle; passing a pointer to an already-owned context returns
`AssetSuite::Result::ErrorInvalidArgument` and leaves that handle unchanged.

`AssetSuite::DestroyContext` takes a pointer to the caller's handle so the SDK
can set it to `nullptr` after successful destruction. Calling
`AssetSuite::DestroyContext(nullptr)` or passing a pointer to a null context
handle, including a repeated destroy through the same handle variable, returns
`AssetSuite::Result::ErrorInvalidContext` instead of causing undefined behavior.

## Logging Callback Contract

Logging is configured per `AssetSuite::ContextHandle` with
`AssetSuite::SetLoggingCallback`. A successful call replaces the context's
previous callback pointer, minimum enabled `AssetSuite::LogLevel`, and opaque
`userData` pointer together. Passing `nullptr` for the callback unregisters
logging for that context and discards the previous callback state.

`AssetSuite::LogLevel` values are ordered from least to most severe:
`Trace`, `Debug`, `Info`, `Warning`, `Error`, and `Fatal`. The configured
minimum level is inclusive: events below it are suppressed, while events equal
to or above it are delivered when a callback is registered.

The callback receives a null-terminated UTF-8 message pointer and the exact
`userData` pointer supplied during registration. The SDK does not take ownership
of `userData`, does not interpret it, and does not manage its lifetime. The
message pointer is valid only for the duration of the callback invocation.
Callback invocation follows the same external synchronization expectations as
other operations on the context.

## Decode Error Contract

Image and mesh decode entry points use shared runtime probing before invoking a
codec. If no registered codec can be selected for the supplied bytes and
source metadata, the public result is `AssetSuite::Result::ErrorUnsupportedFormat`.

Once a codec is selected, malformed source bytes are reported as
`AssetSuite::Result::ErrorMalformedData` when the runtime can classify the
failure as input corruption.

Blob decode entry points preserve the caller's source `AssetSuite::BlobHandle`.
File decode entry points use the same runtime route after loading file bytes,
but their temporary source blob is not exposed or retained after the call.
Decoded image and mesh handles can be inspected through their descriptor APIs
and must be released with `AssetSuite::ReleaseImage` or
`AssetSuite::ReleaseMesh`.

## Usage

Every call goes through a context. Create one, decode assets into handles the
context owns, copy what you need into your own memory, then release the handles
and destroy the context. Every function returns an `AssetSuite::Result`, and
`AssetSuite::GetResultString` turns it into readable text.

```cpp
#include <AssetSuite/AssetSuite.h>

#include <cstdio>

void OnAssetSuiteLog(AssetSuite::LogLevel level, const char* message, void* userData)
{
	(void)level;
	(void)userData;
	std::printf("AssetSuite: %s\n", message);
}

int main()
{
	AssetSuite::ContextHandle context = nullptr;
	AssetSuite::Result result = AssetSuite::CreateContext(nullptr, &context);
	if (result != AssetSuite::Result::Success)
	{
		std::printf("CreateContext failed: %s\n", AssetSuite::GetResultString(result));
		return 1;
	}

	// Optional: route warnings and errors to your own log.
	AssetSuite::SetLoggingCallback(context, &OnAssetSuiteLog, AssetSuite::LogLevel::Warning, nullptr);

	AssetSuite::ImageHandle image = nullptr;
	result = AssetSuite::DecodeImageFromFile(context, "texture.png", &image);
	if (result == AssetSuite::Result::Success)
	{
		AssetSuite::ImageDesc desc = {};
		AssetSuite::GetImageDesc(context, image, &desc);
		std::printf("%u x %u\n", desc.width, desc.height);
		AssetSuite::ReleaseImage(context, &image);
	}

	AssetSuite::DestroyContext(&context);
	return result == AssetSuite::Result::Success ? 0 : 1;
}
```

Files can also be loaded once with `AssetSuite::LoadFile` and decoded from the
returned `AssetSuite::BlobHandle` with `AssetSuite::DecodeImage` or
`AssetSuite::DecodeMesh`; release the blob with `AssetSuite::ReleaseBlob`.

### Decoding an image into your own buffer

`AssetSuite::CopyImagePixels` copies a decoded image into memory the caller
owns, converting it to `RGB8` or `RGBA8`. Rows are written top row first and
tightly packed, so an `RGBA8` copy needs `width * height * 4` bytes. Passing a
null buffer with size zero returns `AssetSuite::Result::ErrorOutputBufferTooSmall`
and reports the required size, which lets callers size their allocation first.

```cpp
#include <AssetSuite/AssetSuite.h>

#include <cstdint>
#include <vector>

AssetSuite::Result LoadRgba8(const char* path, std::vector<uint8_t>& pixels, uint32_t& width, uint32_t& height)
{
	AssetSuite::ContextHandle context = nullptr;
	AssetSuite::Result result = AssetSuite::CreateContext(nullptr, &context);
	if (result != AssetSuite::Result::Success)
	{
		return result;
	}

	AssetSuite::ImageHandle image = nullptr;
	result = AssetSuite::DecodeImageFromFile(context, path, &image);

	AssetSuite::ImageDesc desc = {};
	if (result == AssetSuite::Result::Success)
	{
		result = AssetSuite::GetImageDesc(context, image, &desc);
	}

	uint64_t requiredSize = 0;
	if (result == AssetSuite::Result::Success)
	{
		// Size query: a null buffer reports how many bytes the copy needs.
		result = AssetSuite::CopyImagePixels(context, image, AssetSuite::PixelFormat::RGBA8, nullptr, 0, &requiredSize);
		if (result == AssetSuite::Result::ErrorOutputBufferTooSmall)
		{
			pixels.resize(static_cast<size_t>(requiredSize));
			result = AssetSuite::CopyImagePixels(
				context,
				image,
				AssetSuite::PixelFormat::RGBA8,
				pixels.data(),
				pixels.size(),
				nullptr);
		}
	}

	width = desc.width;
	height = desc.height;

	if (image)
	{
		AssetSuite::ReleaseImage(context, &image);
	}
	AssetSuite::DestroyContext(&context);
	return result;
}
```

The decoded image stays owned by the context until `AssetSuite::ReleaseImage`
or `AssetSuite::DestroyContext`, so it can be copied more than once, for
example into an `RGBA8` texture upload buffer and an `RGB8` thumbnail.

### Copying a submesh into vertex buffers

`AssetSuite::FindMeshSubmesh` finds a submesh by name. For Wavefront OBJ files
that is the `g` group name, such as `Earth_Mesh`. Submeshes can also be
addressed by index, from `0` to `MeshDesc::submeshCount - 1`.
`AssetSuite::CopyMeshVertices` then copies one attribute of that submesh into
memory the caller owns, as a non-indexed triangle list of 32-bit floats: three
per position, normal and tangent, and two per texture coordinate. The size
query works the same way as for `CopyImagePixels`, and copies of different
attributes line up vertex for vertex.

```cpp
#include <AssetSuite/AssetSuite.h>

#include <cstdint>
#include <vector>

AssetSuite::Result CopyAttribute(
	AssetSuite::ContextHandle context,
	AssetSuite::MeshHandle mesh,
	uint32_t submesh,
	AssetSuite::MeshAttributeFlags attribute,
	std::vector<float>& values)
{
	uint64_t requiredSize = 0;
	AssetSuite::Result result = AssetSuite::CopyMeshVertices(context, mesh, submesh, attribute, nullptr, 0, &requiredSize);
	if (result != AssetSuite::Result::ErrorOutputBufferTooSmall)
	{
		return result;
	}

	values.resize(static_cast<size_t>(requiredSize / sizeof(float)));
	return AssetSuite::CopyMeshVertices(context, mesh, submesh, attribute, values.data(), requiredSize, nullptr);
}

AssetSuite::Result LoadEarth(const char* path, std::vector<float>& positions, std::vector<float>& uvs, std::vector<float>& normals)
{
	AssetSuite::ContextHandle context = nullptr;
	AssetSuite::Result result = AssetSuite::CreateContext(nullptr, &context);
	if (result != AssetSuite::Result::Success)
	{
		return result;
	}

	AssetSuite::MeshHandle mesh = nullptr;
	result = AssetSuite::DecodeMeshFromFile(context, path, &mesh);

	uint32_t earth = 0;
	if (result == AssetSuite::Result::Success)
	{
		result = AssetSuite::FindMeshSubmesh(context, mesh, "Earth_Mesh", &earth);
	}
	if (result == AssetSuite::Result::Success)
	{
		result = CopyAttribute(context, mesh, earth, AssetSuite::MeshAttributeFlags::Position, positions);
	}
	if (result == AssetSuite::Result::Success)
	{
		result = CopyAttribute(context, mesh, earth, AssetSuite::MeshAttributeFlags::TexCoord, uvs);
	}
	if (result == AssetSuite::Result::Success)
	{
		result = CopyAttribute(context, mesh, earth, AssetSuite::MeshAttributeFlags::Normal, normals);
	}

	if (mesh)
	{
		AssetSuite::ReleaseMesh(context, &mesh);
	}
	AssetSuite::DestroyContext(&context);
	return result;
}
```

A name that no submesh has returns `AssetSuite::Result::ErrorNotFound`.
To list the submeshes instead, loop from `0` to `MeshDesc::submeshCount - 1`
and call `AssetSuite::GetMeshSubmeshName`. It copies each name as a
null-terminated string and supports the same size query. Triangles before the
first group form a submesh whose name is the empty string.
Requesting an attribute the mesh does not have, such as `TexCoord` for an OBJ
file without `vt` lines, returns `AssetSuite::Result::ErrorUnsupportedFormat`;
`MeshDesc::attributeFlags` says up front which attributes are available.

## Demo

`DemoApplication` (in `source/sdk_demo`) is a small console program that uses
only the installed public header. It decodes an image, copies its pixels with
`CopyImagePixels` and writes them to `output.ppm`, then decodes an OBJ mesh,
finds a submesh with `FindMeshSubmesh` and prints the vertices it copies with
`CopyMeshVertices`. After a build it is in `bin/<Config>/demo` with its sample
assets:

```
DemoApplication [image] [mesh] [submesh]
```

The defaults are `girl_with_pearl_earring.bmp`, `test_mesh.obj` and
`TriangleOne_Mesh`.

## Building and testing

The Visual Studio 2022 solution is generated with Premake.
`scripts/build_and_test.ps1` runs every step below for Debug and Release
(pass `-Premake <path>` if `premake5` is not on `PATH`):

```
premake5 vs2022
msbuild build/AssetSuite.sln /m /p:Configuration=Debug /p:Platform=x64
msbuild build/AssetSuite.sln /m /p:Configuration=Release /p:Platform=x64
vstest.console bin/Debug/tests/UnitTest.dll
vstest.console bin/Release/tests/UnitTest.dll
```

Each configuration produces an SDK layout under `bin/<Config>`:

| Path | Contents |
| --- | --- |
| `bin/<Config>/bin` | `assetsuite_d.dll` (Debug) or `assetsuite_r.dll` (Release) |
| `bin/<Config>/lib` | the matching import library, `assetsuite_d.lib` or `assetsuite_r.lib` |
| `bin/<Config>/inc/AssetSuite` | the public headers |

To consume AssetSuite, add `bin/<Config>/inc` to the include path, link the
import library and ship the DLL next to your executable.

The installed public header surface is validated by `PublicHeaderCompile`, which compiles an external-consumer translation unit and checks that installed headers do not expose platform-specific, STL-owning, or private runtime implementation types. The validation flow also verifies that installed headers remain under `AssetSuite/*.h`.

## Installation

Each [GitHub release](https://github.com/bboczula/AssetSuite/releases) has a
prebuilt SDK, `AssetSuite-<version>-win64.zip`, for Windows x64 and Visual
Studio 2022:

```
AssetSuite-<version>-win64/
  include/AssetSuite/       public headers
  bin/                      assetsuite_r.dll, assetsuite_d.dll and their .pdb files
  lib/                      assetsuite_r.lib, assetsuite_d.lib import libraries
  lib/cmake/AssetSuite/     find_package(AssetSuite) support
  examples/sdk_demo/        the demo with a CMake project and sample assets
  docs/AssetSuite.md        this guide
  README.md                 how to use the package from Visual Studio or CMake
  CHANGELOG.md, LICENSE
```

With CMake, configure with `-DCMAKE_PREFIX_PATH=<sdk>` and then:

```cmake
find_package(AssetSuite 2.0 REQUIRED CONFIG)
target_link_libraries(MyApp PRIVATE AssetSuite::AssetSuite)
```

Without CMake, add `include` to the include path, link `assetsuite_r.lib`
(or `assetsuite_d.lib` in Debug) from `lib`, and ship the matching DLL from
`bin` next to your executable. `docs/SDK.md` is the package README with the
details.

To build the same package from source, run `scripts/build_and_test.ps1` and
then `scripts/package_sdk.ps1`; the zip lands in `dist/`. Pushing a `v*` tag
makes CI build the package and attach it to a GitHub release, with the notes
taken from `CHANGELOG.md`.

Coming from AssetSuite 1.x? `CHANGELOG.md` maps each `Manager` call to its 2.0
replacement.

## License

This library is provided as is, and it uses the MIT license.
