#pragma once

#include "MeshDescriptor.h"

#include <vector>

namespace AssetSuite
{
	struct MeshGeometry;

	class MeshDecoder
	{
	public:
		virtual bool Decode(std::vector<BYTE>& output, BYTE* buffer, MeshDescriptor& descriptor) = 0;

		// Copies the vertex data of the most recent successful Decode into
		// geometry, replacing its contents. Used by the 2.0 runtime, which keeps
		// the data with the mesh handle because decoders are shared and reset on
		// every Decode. Returns false when the decoder cannot provide geometry.
		virtual bool ExportGeometry(MeshGeometry& geometry) const
		{
			(void)geometry;
			return false;
		}
	};
}
