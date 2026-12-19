#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace AssetSuite
{
	// A run of consecutive triangles in MeshGeometry. Submeshes are listed in
	// file order and never empty.
	struct MeshSubmeshRange
	{
		// Group name with trailing whitespace removed. Empty for triangles that
		// come before the first named group.
		std::string name;
		bool hasName = false;
		uint32_t firstTriangle = 0;
		uint32_t triangleCount = 0;
	};

	// Decoded vertex data of a non-indexed triangle list: every triangle
	// corner is its own vertex, three vertices per triangle. Each attribute
	// stream is either empty or holds one entry per vertex, tightly packed:
	// three floats for positions, normals and tangents, two for texCoords.
	struct MeshGeometry
	{
		std::vector<float> positions;
		std::vector<float> normals;
		std::vector<float> texCoords;
		std::vector<float> tangents;
		std::vector<MeshSubmeshRange> submeshes;
	};
}
