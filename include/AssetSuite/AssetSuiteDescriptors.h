#pragma once

#include <cstdint>

#include "AssetSuiteTypes.h"

namespace AssetSuite
{
	struct ContextDesc
	{
		// Must be exactly sizeof(ContextDesc) when a descriptor is supplied.
		uint32_t structSize;
		// Reserved for future use. Must be zero.
		uint32_t flags;
	};

	struct BlobDesc
	{
		// Must be exactly sizeof(BlobDesc) when a descriptor is supplied.
		uint32_t structSize;
		// Number of bytes owned by the blob.
		uint64_t byteSize;
		// Best-known asset format. May be Unknown when the source extension or
		// signature does not identify a supported asset type.
		AssetFormat format;
		// Reserved for future use. Must be zero.
		uint32_t flags;
	};

	struct ImageDesc
	{
		uint32_t structSize;
		uint32_t width;
		uint32_t height;
		PixelFormat format;
		uint32_t mipCount;
		uint32_t arraySize;
	};

	// Describes a decoded mesh. Meshes are triangle lists, so the number of
	// triangles is indexCount / 3.
	struct MeshDesc
	{
		uint32_t structSize;
		// Number of vertices, where a vertex is one combination of the
		// attributes in attributeFlags. Wavefront OBJ meshes are decoded
		// without vertex sharing: every triangle corner is its own vertex, so
		// vertexCount equals indexCount.
		uint32_t vertexCount;
		// Number of triangle-list indices, three per triangle. When
		// MeshAttributeFlags::Index is not set the mesh has no separate index
		// data and the indices are implicitly 0, 1, 2, ... indexCount - 1.
		uint32_t indexCount;
		// Number of submeshes. For Wavefront OBJ each "g" group with at least
		// one triangle is a submesh, and triangles before the first group form
		// one more.
		uint32_t submeshCount;
		// Bitmask of MeshAttributeFlags values available for every vertex.
		uint32_t attributeFlags;
	};
}
