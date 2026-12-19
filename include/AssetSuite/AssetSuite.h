#pragma once

#include <cstdint>

#include "AssetSuiteDescriptors.h"
#include "AssetSuiteHandles.h"
#include "AssetSuiteTypes.h"

namespace AssetSuite
{
	// Creates a runtime context. Passing nullptr for desc uses default settings.
	// outContext must point to a null handle and receives ownership of the
	// created handle on success.
	ASSET_SUITE_API Result CreateContext(const ContextDesc* desc, ContextHandle* outContext);

	// Destroys a runtime context and sets the caller's handle to nullptr on
	// success. Passing nullptr or a pointer to a null handle returns
	// Result::ErrorInvalidContext.
	ASSET_SUITE_API Result DestroyContext(ContextHandle* context);

	// Registers, replaces, or unregisters the logging callback for a runtime
	// context. A successful registration replaces the previous callback,
	// minimum level, and userData together. Passing nullptr for callback
	// unregisters logging and discards the previous callback state.
	//
	// LogLevel values are ordered from least to most severe. Events with a
	// level numerically lower than minLevel are suppressed, and events with a
	// level equal to or greater than minLevel are delivered when a callback is
	// registered.
	//
	// The callback does not take ownership of message. The message pointer is
	// null-terminated UTF-8 and remains valid only for the duration of the
	// callback invocation. userData is stored without interpretation and passed
	// back unchanged. Callback invocation follows the context's external
	// synchronization requirements. Passing a null context returns
	// Result::ErrorInvalidContext.
	ASSET_SUITE_API Result SetLoggingCallback(
		ContextHandle context,
		LoggingCallback callback,
		LogLevel minLevel,
		void* userData);

	// Loads a file into a runtime-owned blob. outBlob must point to a null
	// handle and receives ownership of the created blob handle on success.
	//
	// The blob bytes and source metadata are owned by the context. The caller
	// retains ownership of filePath and may release or mutate that string after
	// the call returns. A returned blob remains valid until ReleaseBlob is
	// called for the same context, or until the owning context is destroyed.
	// Blob operations follow the context's external synchronization
	// requirements.
	//
	// Passing a null context returns Result::ErrorInvalidContext. Passing a
	// null filePath, null outBlob, or non-null *outBlob returns
	// Result::ErrorInvalidArgument. Missing files return
	// Result::ErrorFileNotFound. Existing files that cannot be opened or read
	// return Result::ErrorIoFailure.
	ASSET_SUITE_API Result LoadFile(ContextHandle context, const char* filePath, BlobHandle* outBlob);

	// Decodes a runtime-owned blob into a runtime-owned image. outImage must
	// point to a null handle and receives the created image handle on success.
	// The source blob remains owned by the context and is not released by this
	// call.
	//
	// Passing a null context returns Result::ErrorInvalidContext. Passing an
	// invalid blob handle, including a handle from another context, returns
	// Result::ErrorInvalidHandle. Passing a null outImage or non-null
	// *outImage returns Result::ErrorInvalidArgument. Inputs that cannot be
	// routed to a registered image codec return
	// Result::ErrorUnsupportedFormat. Recognized but malformed image bytes
	// return Result::ErrorMalformedData where the selected codec can
	// distinguish malformed input.
	ASSET_SUITE_API Result DecodeImage(ContextHandle context, BlobHandle blob, ImageHandle* outImage);

	// Loads a file and decodes it into a runtime-owned image using the same
	// runtime probing and codec invocation path as DecodeImage. The temporary
	// file bytes are owned only for the duration of this call.
	ASSET_SUITE_API Result DecodeImageFromFile(ContextHandle context, const char* filePath, ImageHandle* outImage);

	// Decodes a runtime-owned blob into a runtime-owned mesh. Ownership,
	// validation, probing, and error mapping follow DecodeImage.
	ASSET_SUITE_API Result DecodeMesh(ContextHandle context, BlobHandle blob, MeshHandle* outMesh);

	// Loads a file and decodes it into a runtime-owned mesh using the same
	// runtime probing and codec invocation path as DecodeMesh. The temporary
	// file bytes are owned only for the duration of this call.
	ASSET_SUITE_API Result DecodeMeshFromFile(ContextHandle context, const char* filePath, MeshHandle* outMesh);

	// Writes the descriptor for a runtime-owned image handle. Passing a null
	// context returns Result::ErrorInvalidContext. Passing a null outDesc
	// returns Result::ErrorInvalidArgument. Passing a null, stale, or
	// foreign-context image handle returns Result::ErrorInvalidHandle.
	ASSET_SUITE_API Result GetImageDesc(ContextHandle context, ImageHandle image, ImageDesc* outDesc);

	// Writes the descriptor for a runtime-owned mesh handle. Validation and
	// result mapping follow GetImageDesc.
	ASSET_SUITE_API Result GetMeshDesc(ContextHandle context, MeshHandle mesh, MeshDesc* outDesc);

	// Copies the decoded pixels of a runtime-owned image into a caller-owned
	// buffer, converting them to format. Pixels are written top row first,
	// left to right, tightly packed with no row padding, so the required size
	// is width * height * 3 for PixelFormat::RGB8 and width * height * 4 for
	// PixelFormat::RGBA8. Converting RGB8 to RGBA8 writes an alpha of 255;
	// converting RGBA8 to RGB8 drops alpha. The image remains owned by the
	// context and is not modified.
	//
	// outByteCount is optional. When it is not null it receives the number of
	// bytes written on success, the required size on
	// Result::ErrorOutputBufferTooSmall, and zero on any other failure. Passing
	// a null destination with destinationSize zero is a valid size query: it
	// returns Result::ErrorOutputBufferTooSmall with the required size.
	//
	// Passing a null context returns Result::ErrorInvalidContext. Passing a
	// null, stale, or foreign-context image handle returns
	// Result::ErrorInvalidHandle. Requesting a format other than RGB8 or RGBA8,
	// or passing a null destination with a non-zero destinationSize, returns
	// Result::ErrorInvalidArgument. Images whose decoded format cannot be
	// converted return Result::ErrorUnsupportedFormat. A destinationSize below
	// the required size returns Result::ErrorOutputBufferTooSmall and writes
	// nothing to destination.
	ASSET_SUITE_API Result CopyImagePixels(
		ContextHandle context,
		ImageHandle image,
		PixelFormat format,
		void* destination,
		uint64_t destinationSize,
		uint64_t* outByteCount);

	// Finds a submesh of a runtime-owned mesh by name and writes its index to
	// outSubmeshIndex. Submesh indices run from 0 to MeshDesc::submeshCount - 1
	// in file order. For Wavefront OBJ the name is the "g" group name, such as
	// "Earth_Mesh", compared case-sensitively and without trailing whitespace.
	// Triangles before the first group form a submesh with no name, which no
	// name finds. A group without triangles is not a submesh. When several
	// submeshes share a name, the first one is found.
	//
	// Passing a null context returns Result::ErrorInvalidContext. Passing a
	// null, stale, or foreign-context mesh handle returns
	// Result::ErrorInvalidHandle. Passing a null or empty name, or a null
	// outSubmeshIndex, returns Result::ErrorInvalidArgument. A name that no
	// submesh has returns Result::ErrorNotFound. outSubmeshIndex is written
	// only on success.
	ASSET_SUITE_API Result FindMeshSubmesh(
		ContextHandle context,
		MeshHandle mesh,
		const char* name,
		uint32_t* outSubmeshIndex);

	// Copies the name of a submesh into a caller-owned buffer as a
	// null-terminated UTF-8 string. Together with MeshDesc::submeshCount this
	// lists every submesh of a mesh without reading the source file again. For
	// Wavefront OBJ the name is the "g" group name without trailing whitespace,
	// the same name FindMeshSubmesh looks up. A submesh with no name, such as
	// triangles before the first group, has the empty string.
	//
	// outByteCount is optional. When it is not null it receives the number of
	// bytes written including the terminating null on success, the required
	// size on Result::ErrorOutputBufferTooSmall, and zero on any other failure.
	// Passing a null destination with destinationSize zero is a valid size
	// query: it returns Result::ErrorOutputBufferTooSmall with the required
	// size.
	//
	// Passing a null context returns Result::ErrorInvalidContext. Passing a
	// null, stale, or foreign-context mesh handle returns
	// Result::ErrorInvalidHandle. A submeshIndex not below
	// MeshDesc::submeshCount, or a null destination with a non-zero
	// destinationSize, returns Result::ErrorInvalidArgument. A destinationSize
	// below the required size returns Result::ErrorOutputBufferTooSmall and
	// writes nothing to destination.
	ASSET_SUITE_API Result GetMeshSubmeshName(
		ContextHandle context,
		MeshHandle mesh,
		uint32_t submeshIndex,
		char* destination,
		uint64_t destinationSize,
		uint64_t* outByteCount);

	// Copies one vertex attribute of one submesh into a caller-owned buffer as
	// 32-bit floats. The data is a non-indexed triangle list: three vertices
	// per triangle, in file order, with quads split into two triangles. Each
	// vertex is tightly packed with no padding:
	//   MeshAttributeFlags::Position  x, y, z    (3 floats)
	//   MeshAttributeFlags::Normal    x, y, z    (3 floats)
	//   MeshAttributeFlags::TexCoord  u, v       (2 floats, as stored in the file)
	//   MeshAttributeFlags::Tangent   x, y, z    (3 floats, one per triangle,
	//                                             derived from UVs, not normalized)
	// so the required size is triangleCount * 3 * components * 4 bytes. Copies of different attributes of the same submesh line up vertex
	// for vertex. Normals come from the file, or are flat per-triangle normals
	// where the file has none. The destination needs no particular alignment.
	// The mesh remains owned by the context and is not modified.
	//
	// outByteCount is optional. When it is not null it receives the number of
	// bytes written on success, the required size on
	// Result::ErrorOutputBufferTooSmall, and zero on any other failure. Passing
	// a null destination with destinationSize zero is a valid size query: it
	// returns Result::ErrorOutputBufferTooSmall with the required size.
	//
	// Passing a null context returns Result::ErrorInvalidContext. Passing a
	// null, stale, or foreign-context mesh handle returns
	// Result::ErrorInvalidHandle. Passing an attribute other than exactly one of
	// Position, Normal, TexCoord or Tangent, a submeshIndex not below
	// MeshDesc::submeshCount, or a null destination with a non-zero
	// destinationSize returns Result::ErrorInvalidArgument. Requesting an
	// attribute that is not set in MeshDesc::attributeFlags returns
	// Result::ErrorUnsupportedFormat. A destinationSize below the required size
	// returns Result::ErrorOutputBufferTooSmall and writes nothing to
	// destination.
	ASSET_SUITE_API Result CopyMeshVertices(
		ContextHandle context,
		MeshHandle mesh,
		uint32_t submeshIndex,
		MeshAttributeFlags attribute,
		void* destination,
		uint64_t destinationSize,
		uint64_t* outByteCount);

	// Releases a runtime-owned image handle and sets the caller's handle to
	// nullptr on success. Passing a null context returns
	// Result::ErrorInvalidContext. Passing nullptr, a pointer to a null image
	// handle, a stale handle, or a handle from another context returns
	// Result::ErrorInvalidHandle.
	ASSET_SUITE_API Result ReleaseImage(ContextHandle context, ImageHandle* image);

	// Releases a runtime-owned mesh handle and sets the caller's handle to
	// nullptr on success. Validation and result mapping follow ReleaseImage.
	ASSET_SUITE_API Result ReleaseMesh(ContextHandle context, MeshHandle* mesh);

	// Releases a runtime-owned blob and sets the caller's handle to nullptr on
	// success. Memory and metadata behind the blob are invalid immediately
	// after a successful release.
	//
	// The blob must have been created by LoadFile on the same context. Passing
	// a null context returns Result::ErrorInvalidContext. Passing nullptr, a
	// pointer to a null blob handle, a stale handle, or a handle from another
	// context returns Result::ErrorInvalidHandle. On failure, the caller's blob
	// value is preserved.
	ASSET_SUITE_API Result ReleaseBlob(ContextHandle context, BlobHandle* blob);
}
