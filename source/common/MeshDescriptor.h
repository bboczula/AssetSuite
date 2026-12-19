#pragma once

#include <Windows.h>

namespace AssetSuite
{
	struct MeshDescriptor
	{
		UINT numOfVertices;
		UINT numOfIndices;
		// Filled by mesh decoders for the 2.0 runtime, which maps them to
		// MeshDesc. The legacy Manager API does not read or write these fields.
		UINT numOfSubmeshes = 0;
		bool hasPositions = false;
		bool hasNormals = false;
		bool hasTexCoords = false;
		bool hasTangents = false;
	};
}
