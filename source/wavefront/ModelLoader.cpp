#include "pch.h"

#include "ModelLoader.h"

#include <algorithm>
#include <atomic>
#include <charconv>
#include <cstring>
#include <thread>

AssetSuite::ModelLoader::ModelLoader()
	: vertexHandler(nullptr), normalHandler(nullptr), faceHandler(nullptr), groupHandler(nullptr), defaultHandler(nullptr), textureHandler(nullptr), currentFile("")
{
	vertexHandler = new VertexHandler;
	normalHandler = new NormalHandler;
	faceHandler = new FaceHandler;
	groupHandler = new GroupHandler(faceHandler);
	textureHandler = new TextureHandler;
	defaultHandler = new DefaultHandler;

	// Define chain of responsibility
	vertexHandler->SetNext(normalHandler)->SetNext(textureHandler)->SetNext(faceHandler)->SetNext(groupHandler)->SetNext(defaultHandler);
}

AssetSuite::ModelLoader::~ModelLoader()
{
	if (vertexHandler)
	{
		delete vertexHandler;
		vertexHandler = nullptr;
	}

	if (normalHandler)
	{
		delete normalHandler;
		normalHandler = nullptr;
	}

	if (faceHandler)
	{
		delete faceHandler;
		faceHandler = nullptr;
	}

	if (groupHandler)
	{
		delete groupHandler;
		groupHandler = nullptr;
	}

	if (textureHandler)
	{
		delete textureHandler;
		textureHandler = nullptr;
	}

	if (defaultHandler)
	{
		delete defaultHandler;
		defaultHandler = nullptr;
	}
}

namespace
{
	// Indices that a negative (relative) OBJ index resolved inside a chunk
	// carry this bit until the chunk's offset in the whole file is known.
	constexpr unsigned int ChunkRelativeBit = 0x80000000u;
	constexpr long long ChunkRelativeBias = 0x40000000;

	bool IsSeparator(char c)
	{
		return c == ' ' || c == '\t';
	}

	// Splits [begin, end) into whitespace separated tokens, like the
	// strtok-based ProcessLine. A trailing '\r' stays on the last token.
	struct TokenReader
	{
		const char* cursor;
		const char* end;

		bool Next(const char*& tokenBegin, const char*& tokenEnd)
		{
			while (cursor < end && IsSeparator(*cursor))
			{
				++cursor;
			}
			if (cursor == end)
			{
				return false;
			}
			tokenBegin = cursor;
			while (cursor < end && !IsSeparator(*cursor))
			{
				++cursor;
			}
			tokenEnd = cursor;
			return true;
		}

		bool NextFloat(float& value)
		{
			const char* begin;
			const char* tokenEnd;
			if (!Next(begin, tokenEnd))
			{
				return false;
			}
			if (*begin == '+')
			{
				++begin;
			}
			return std::from_chars(begin, tokenEnd, value).ec == std::errc();
		}
	};

	bool TokenIs(const char* begin, const char* end, const char* keyword)
	{
		const size_t length = std::strlen(keyword);
		return static_cast<size_t>(end - begin) == length && std::memcmp(begin, keyword, length) == 0;
	}

	// Turns a 1-based or negative OBJ index into a 0-based one. Negative
	// indices count back from the elements read so far in this chunk.
	bool ResolveIndex(const char* begin, const char* end, size_t chunkCount, unsigned int& index)
	{
		long long value = 0;
		if (std::from_chars(begin, end, value).ec != std::errc() || value == 0)
		{
			return false;
		}
		if (value > 0)
		{
			index = static_cast<unsigned int>(value - 1);
			return value <= ChunkRelativeBit;
		}
		const long long resolved = static_cast<long long>(chunkCount) + value;
		// May point into an earlier chunk, so the merge adds the number of
		// elements before this chunk. Stored biased to stay non-negative.
		if (resolved < -ChunkRelativeBias || resolved >= ChunkRelativeBias)
		{
			return false;
		}
		index = static_cast<unsigned int>(resolved + ChunkRelativeBias) | ChunkRelativeBit;
		return true;
	}

	// What one thread reads from its part of the file.
	struct ObjChunk
	{
		std::vector<MiniMath::Point3D> vertices;
		std::vector<MiniMath::Point2D> texCoords;
		std::vector<MiniMath::Vector3D> normals;
		std::vector<Face> faces;
		std::vector<std::pair<std::string, unsigned int>> groups;
		bool ok = true;
	};

	struct ObjCorner
	{
		unsigned int vertex;
		unsigned int texture;
		unsigned int normal;
		bool hasTexture;
		bool hasNormal;
	};

	bool ParseFace(TokenReader& reader, ObjChunk& chunk, std::vector<ObjCorner>& corners)
	{
		corners.clear();
		const char* begin;
		const char* end;
		while (reader.Next(begin, end))
		{
			ObjCorner corner = {};
			const char* slash = std::find(begin, end, '/');
			if (!ResolveIndex(begin, slash, chunk.vertices.size(), corner.vertex))
			{
				return false;
			}
			if (slash != end)
			{
				const char* textureBegin = slash + 1;
				const char* secondSlash = std::find(textureBegin, end, '/');
				if (textureBegin != secondSlash)
				{
					if (!ResolveIndex(textureBegin, secondSlash, chunk.texCoords.size(), corner.texture))
					{
						return false;
					}
					corner.hasTexture = true;
				}
				// A trailing '\r' is not part of the number.
				const char* normalEnd = end;
				while (normalEnd > secondSlash && (normalEnd[-1] == '\r' || normalEnd[-1] == '\n'))
				{
					--normalEnd;
				}
				if (secondSlash != end && secondSlash + 1 != normalEnd)
				{
					if (!ResolveIndex(secondSlash + 1, normalEnd, chunk.normals.size(), corner.normal))
					{
						return false;
					}
					corner.hasNormal = true;
				}
			}
			corners.push_back(corner);
		}
		if (corners.size() < 3)
		{
			return false;
		}

		// Fan triangulation, the same split FaceHandler makes.
		for (size_t t = 0; t + 2 < corners.size(); t++)
		{
			Face face;
			const ObjCorner* triangle[3] = { &corners[0], &corners[t + 1], &corners[t + 2] };
			for (const ObjCorner* corner : triangle)
			{
				face.vertexIndex.push_back(corner->vertex);
				if (corner->hasTexture)
				{
					face.textureIndex.push_back(corner->texture);
				}
				if (corner->hasNormal)
				{
					face.normalIndex.push_back(corner->normal);
				}
			}
			chunk.faces.push_back(face);
		}
		return true;
	}

	void ParseChunk(const char* begin, const char* end, ObjChunk& chunk)
	{
		std::vector<ObjCorner> corners;
		const char* line = begin;
		while (line < end)
		{
			const char* lineEnd = static_cast<const char*>(std::memchr(line, '\n', static_cast<size_t>(end - line)));
			if (!lineEnd)
			{
				lineEnd = end;
			}

			TokenReader reader{ line, lineEnd };
			const char* keyBegin;
			const char* keyEnd;
			if (reader.Next(keyBegin, keyEnd))
			{
				const size_t keyLength = static_cast<size_t>(keyEnd - keyBegin);
				bool ok = true;
				if (keyLength == 1 && keyBegin[0] == 'v')
				{
					float x, y, z;
					ok = reader.NextFloat(x) && reader.NextFloat(y) && reader.NextFloat(z);
					if (ok)
					{
						chunk.vertices.emplace_back(x, y, z);
					}
				}
				else if (keyLength == 2 && keyBegin[0] == 'v' && keyBegin[1] == 'n')
				{
					float x, y, z;
					ok = reader.NextFloat(x) && reader.NextFloat(y) && reader.NextFloat(z);
					if (ok)
					{
						chunk.normals.emplace_back(x, y, z);
					}
				}
				else if (keyLength == 2 && keyBegin[0] == 'v' && keyBegin[1] == 't')
				{
					float u, v = 0.0f;
					ok = reader.NextFloat(u);
					reader.NextFloat(v);
					if (ok)
					{
						chunk.texCoords.emplace_back(u, v);
					}
				}
				else if (keyLength == 1 && keyBegin[0] == 'f')
				{
					ok = ParseFace(reader, chunk, corners);
				}
				else if (keyLength == 1 && keyBegin[0] == 'g')
				{
					// Only the first name counts, as in GroupHandler.
					const char* nameBegin = keyEnd;
					const char* nameEnd = keyEnd;
					reader.Next(nameBegin, nameEnd);
					chunk.groups.emplace_back(std::string(nameBegin, nameEnd), static_cast<unsigned int>(chunk.faces.size()));
				}
				if (!ok)
				{
					chunk.ok = false;
					return;
				}
			}
			line = lineEnd + 1;
		}
	}

	// Adds the elements of earlier chunks to indices that were resolved
	// from a negative OBJ index.
	void RebaseIndices(FaceIndices& indices, unsigned int offset)
	{
		for (size_t i = 0; i < indices.size(); i++)
		{
			if (indices[i] & ChunkRelativeBit)
			{
				// A result below zero wraps to a huge index that validation rejects.
				const long long resolved = static_cast<long long>(indices[i] & ~ChunkRelativeBit) - ChunkRelativeBias + offset;
				indices[i] = static_cast<unsigned int>(resolved);
			}
		}
	}

	// Runs work(begin, end) over [0, count) split across the hardware threads.
	template <typename Work>
	void ParallelFor(size_t count, size_t minimumPerThread, Work work)
	{
		const size_t hardware = (std::max)(1u, std::thread::hardware_concurrency());
		const size_t threads = (std::max<size_t>)(1, (std::min)(hardware, count / (std::max<size_t>)(minimumPerThread, 1)));
		if (threads <= 1)
		{
			work(size_t(0), count);
			return;
		}
		std::vector<std::thread> pool;
		const size_t step = (count + threads - 1) / threads;
		for (size_t begin = 0; begin < count; begin += step)
		{
			pool.emplace_back(work, begin, (std::min)(begin + step, count));
		}
		for (auto& thread : pool)
		{
			thread.join();
		}
	}
}

bool AssetSuite::ModelLoader::Decode(std::vector<BYTE>& output, BYTE* buffer, MeshDescriptor& descriptor)
{
	// Need to reset buffers
	Reset();

	const char* data = reinterpret_cast<const char*>(buffer);
	const size_t size = std::strlen(data);

	// Split the file into one chunk per thread at line boundaries. Every chunk
	// is parsed on its own and the results are joined in file order.
	const size_t hardware = (std::max)(1u, std::thread::hardware_concurrency());
	constexpr size_t MinimumChunkBytes = 4 * 1024 * 1024;
	const size_t chunkCount = (std::max<size_t>)(1, (std::min)(hardware, size / MinimumChunkBytes));
	std::vector<std::pair<const char*, const char*>> ranges;
	const char* cursor = data;
	for (size_t i = 0; i < chunkCount && cursor < data + size; i++)
	{
		const char* end = (i + 1 == chunkCount) ? data + size : (std::min)(data + size, cursor + size / chunkCount);
		if (end < data + size)
		{
			const char* newline = static_cast<const char*>(std::memchr(end, '\n', static_cast<size_t>(data + size - end)));
			end = newline ? newline + 1 : data + size;
		}
		ranges.emplace_back(cursor, end);
		cursor = end;
	}

	std::vector<ObjChunk> chunks(ranges.size());
	if (ranges.size() == 1)
	{
		ParseChunk(ranges[0].first, ranges[0].second, chunks[0]);
	}
	else
	{
		std::vector<std::thread> pool;
		for (size_t i = 0; i < ranges.size(); i++)
		{
			pool.emplace_back([&, i] { ParseChunk(ranges[i].first, ranges[i].second, chunks[i]); });
		}
		for (auto& thread : pool)
		{
			thread.join();
		}
	}

	// Join the chunks. Indices from a negative OBJ index are shifted by the
	// number of elements in the chunks before them.
	size_t vertexTotal = 0, texCoordTotal = 0, normalTotal = 0, faceTotal = 0;
	for (const auto& chunk : chunks)
	{
		if (!chunk.ok)
		{
			return false;
		}
		vertexTotal += chunk.vertices.size();
		texCoordTotal += chunk.texCoords.size();
		normalTotal += chunk.normals.size();
		faceTotal += chunk.faces.size();
	}
	if (faceTotal >= ChunkRelativeBit / 3 || vertexTotal >= ChunkRelativeBit)
	{
		return false;
	}

	auto& vertices = vertexHandler->vertices;
	auto& texCoords = textureHandler->textureCoord;
	auto& normals = normalHandler->normals;
	auto& faces = faceHandler->faces;
	vertices.reserve(vertexTotal);
	texCoords.reserve(texCoordTotal);
	normals.reserve(normalTotal);
	faces.resize(faceTotal);

	std::vector<size_t> faceOffsets(chunks.size());
	unsigned int vertexOffset = 0, texCoordOffset = 0, normalOffset = 0;
	std::vector<std::thread> pool;
	for (size_t i = 0; i < chunks.size(); i++)
	{
		ObjChunk& chunk = chunks[i];
		const size_t faceOffset = (i == 0) ? 0 : faceOffsets[i - 1] + chunks[i - 1].faces.size();
		faceOffsets[i] = faceOffset;
		for (const auto& group : chunk.groups)
		{
			groupHandler->groupOffset.emplace_back(group.first, static_cast<unsigned int>(faceOffset + group.second));
		}
		vertices.insert(vertices.end(), chunk.vertices.begin(), chunk.vertices.end());
		texCoords.insert(texCoords.end(), chunk.texCoords.begin(), chunk.texCoords.end());
		normals.insert(normals.end(), chunk.normals.begin(), chunk.normals.end());
		pool.emplace_back([&faces, &chunk, faceOffset, vertexOffset, texCoordOffset, normalOffset]
		{
			for (size_t f = 0; f < chunk.faces.size(); f++)
			{
				Face& face = chunk.faces[f];
				RebaseIndices(face.vertexIndex, vertexOffset);
				RebaseIndices(face.textureIndex, texCoordOffset);
				RebaseIndices(face.normalIndex, normalOffset);
				faces[faceOffset + f] = face;
			}
		});
		vertexOffset += static_cast<unsigned int>(chunk.vertices.size());
		texCoordOffset += static_cast<unsigned int>(chunk.texCoords.size());
		normalOffset += static_cast<unsigned int>(chunk.normals.size());
	}
	for (auto& thread : pool)
	{
		thread.join();
	}
	chunks.clear();

	// Reject faces that reference missing data before anything indexes it, so
	// a malformed file cannot cause an out-of-bounds read.
	if (!HasValidFaceIndices())
	{
		return false;
	}

	if (!normalHandler->normals.size())
	{
		GenerateNormals();
	}

	if (normalHandler->normals.size())
	{
		GenerateTangents();
	}

	FillDescriptor(descriptor);

	return true;
}

void AssetSuite::ModelLoader::FillDescriptor(MeshDescriptor& descriptor) const
{
	// The decoded mesh is a non-indexed triangle list: quads are split into two
	// triangles and every triangle corner becomes its own vertex, because OBJ
	// indexes positions, UVs and normals separately. Both counts are therefore
	// three per triangle, and the triangle count is numOfIndices / 3.
	const auto numOfTriangles = static_cast<UINT>(faceHandler->faces.size());
	descriptor.numOfVertices = numOfTriangles * 3;
	descriptor.numOfIndices = numOfTriangles * 3;

	descriptor.numOfSubmeshes = static_cast<UINT>(BuildSubmeshRanges().size());

	descriptor.hasPositions = false;
	descriptor.hasNormals = false;
	descriptor.hasTexCoords = false;
	descriptor.hasTangents = false;
	if (numOfTriangles == 0)
	{
		return;
	}

	// Decode generates flat normals when the file has none, so every decoded
	// triangle has positions and normals.
	descriptor.hasPositions = true;
	descriptor.hasNormals = true;

	bool everyTriangleHasTexCoords = true;
	for (const auto& face : faceHandler->faces)
	{
		if (face.textureIndex.size() < 3)
		{
			everyTriangleHasTexCoords = false;
			break;
		}
	}

	// Tangents are derived from texture coordinates, so they are only
	// meaningful when every triangle has them.
	descriptor.hasTexCoords = everyTriangleHasTexCoords;
	descriptor.hasTangents = everyTriangleHasTexCoords;
}

bool AssetSuite::ModelLoader::HasValidFaceIndices() const
{
	const size_t numOfVertices = vertexHandler->vertices.size();
	const size_t numOfTexCoords = textureHandler->textureCoord.size();
	const size_t numOfNormals = normalHandler->normals.size();
	for (const auto& face : faceHandler->faces)
	{
		// Only the first three corners of a face are used.
		if (face.vertexIndex.size() < 3)
		{
			return false;
		}
		for (size_t corner = 0; corner < 3; corner++)
		{
			if (face.vertexIndex[corner] >= numOfVertices)
			{
				return false;
			}
			if (corner < face.textureIndex.size() && face.textureIndex[corner] >= numOfTexCoords)
			{
				return false;
			}
			if (corner < face.normalIndex.size() && face.normalIndex[corner] >= numOfNormals)
			{
				return false;
			}
		}
	}
	return true;
}

std::vector<AssetSuite::MeshSubmeshRange> AssetSuite::ModelLoader::BuildSubmeshRanges() const
{
	// A submesh is a run of triangles under one "g" statement. Triangles that
	// come before the first group form a submesh of their own without a name,
	// and a group with no triangles is not a submesh.
	const auto numOfTriangles = static_cast<uint32_t>(faceHandler->faces.size());
	const auto& groups = groupHandler->groupOffset;
	std::vector<MeshSubmeshRange> ranges;

	const uint32_t firstGroupOffset = groups.empty() ? numOfTriangles : groups.front().second;
	if (firstGroupOffset > 0)
	{
		ranges.push_back({ std::string(), false, 0, firstGroupOffset });
	}

	for (size_t i = 0; i < groups.size(); i++)
	{
		const uint32_t begin = groups[i].second;
		const uint32_t end = (i + 1 < groups.size()) ? groups[i + 1].second : numOfTriangles;
		if (end <= begin)
		{
			continue;
		}

		// Lines are split on spaces only, so a CRLF file leaves "\r" on the
		// name. The legacy group lookup keeps that behavior; submesh names
		// drop trailing whitespace so "Earth_Mesh" finds "Earth_Mesh\r".
		std::string name = groups[i].first;
		const size_t last = name.find_last_not_of(" \t\r\n");
		name.erase(last == std::string::npos ? 0 : last + 1);
		ranges.push_back({ std::move(name), true, begin, end - begin });
	}

	return ranges;
}

bool AssetSuite::ModelLoader::ExportGeometry(MeshGeometry& geometry) const
{
	geometry = MeshGeometry();

	MeshDescriptor descriptor = {};
	FillDescriptor(descriptor);

	const size_t numOfVertices = static_cast<size_t>(descriptor.numOfVertices);
	geometry.positions.resize(numOfVertices * 3);
	geometry.normals.resize(numOfVertices * 3);
	if (descriptor.hasTexCoords)
	{
		geometry.texCoords.resize(numOfVertices * 2);
	}
	if (descriptor.hasTangents)
	{
		geometry.tangents.resize(numOfVertices * 3);
	}

	const auto& faces = faceHandler->faces;
	const auto& vertices = vertexHandler->vertices;
	const auto& normals = normalHandler->normals;
	const auto& tangents = normalHandler->tangents;
	const auto& texCoords = textureHandler->textureCoord;

	// Every face writes its own three vertices, so faces can be expanded in
	// parallel. Each range reports failure through its own flag.
	std::vector<char> failed((std::max)(1u, std::thread::hardware_concurrency()) + 1, 0);
	std::atomic<size_t> nextSlot{ 0 };
	ParallelFor(faces.size(), 65536, [&](size_t begin, size_t end)
	{
		char& rangeFailed = failed[nextSlot++];
		float* position = geometry.positions.data() + begin * 9;
		float* normal = geometry.normals.data() + begin * 9;
		float* texCoord = descriptor.hasTexCoords ? geometry.texCoords.data() + begin * 6 : nullptr;
		float* tangent = descriptor.hasTangents ? geometry.tangents.data() + begin * 9 : nullptr;
		for (size_t f = begin; f < end; f++)
		{
			const Face& face = faces[f];
			if (face.vertexIndex.size() < 3)
			{
				rangeFailed = 1;
				return;
			}

			// A file with "vn" lines can still have faces without normal indices,
			// such as "f 1 2 3". Those get the flat face normal, the same normal
			// Decode generates when the file has no normals at all.
			const bool hasFaceNormals = face.normalIndex.size() >= 3;
			MiniMath::Vector3D flatNormal(0.0f, 0.0f, 0.0f);
			if (!hasFaceNormals)
			{
				auto p1 = vertices[face.vertexIndex[0]];
				auto p2 = vertices[face.vertexIndex[1]];
				auto p3 = vertices[face.vertexIndex[2]];
				flatNormal = MiniMath::CrossProduct(
					static_cast<MiniMath::Vector3D>(p2 - p1),
					static_cast<MiniMath::Vector3D>(p3 - p1));
				flatNormal.Normalize();
			}

			for (size_t corner = 0; corner < 3; corner++)
			{
				const auto& vertex = vertices[face.vertexIndex[corner]];
				*position++ = vertex.x;
				*position++ = vertex.y;
				*position++ = vertex.z;

				if (hasFaceNormals && face.normalIndex[corner] >= normals.size())
				{
					rangeFailed = 1;
					return;
				}
				const MiniMath::Vector3D& n = hasFaceNormals ? normals[face.normalIndex[corner]] : flatNormal;
				*normal++ = n.x;
				*normal++ = n.y;
				*normal++ = n.z;

				if (texCoord)
				{
					const auto& uv = texCoords[face.textureIndex[corner]];
					*texCoord++ = uv.x;
					*texCoord++ = uv.y;
				}

				if (tangent)
				{
					if (corner >= face.tangentIndex.size() || face.tangentIndex[corner] >= tangents.size())
					{
						rangeFailed = 1;
						return;
					}
					const auto& t = tangents[face.tangentIndex[corner]];
					*tangent++ = t.x;
					*tangent++ = t.y;
					*tangent++ = t.z;
				}
			}
		}
	});
	if (std::find(failed.begin(), failed.end(), 1) != failed.end())
	{
		geometry = MeshGeometry();
		return false;
	}

	geometry.submeshes = BuildSubmeshRanges();
	return true;
}

void AssetSuite::ModelLoader::GenerateNormals()
{
	unsigned int normalIndicesCount = 0;
	// Generate Normals
	for (unsigned int i = 0; i < faceHandler->faces.size(); i++)
	{
		// Assemble vertices for particular face
		auto p1 = vertexHandler->GetVertexAt(faceHandler->faces[i].vertexIndex[0]);
		auto p2 = vertexHandler->GetVertexAt(faceHandler->faces[i].vertexIndex[1]);
		auto p3 = vertexHandler->GetVertexAt(faceHandler->faces[i].vertexIndex[2]);

		// Calculate two vectors
		auto a = static_cast<MiniMath::Vector3D>(p2 - p1);
		auto b = static_cast<MiniMath::Vector3D>(p3 - p1);

		// Caluclate cross product and normalize
		MiniMath::Vector3D crossProduct = MiniMath::CrossProduct(a, b);
		crossProduct.Normalize();

		// Push new normal to the normals heap
		normalHandler->normals.push_back(crossProduct);

		// Now push to the normal
		for (int j = 0; j < 3; j++)
		{
			faceHandler->faces[i].normalIndex.push_back(normalIndicesCount);
		}
		normalIndicesCount++;
	}
}

void AssetSuite::ModelLoader::GenerateTangents()
{
	// One tangent per face, stored at the face's index, so faces can be
	// processed in parallel.
	auto& faces = faceHandler->faces;
	auto& tangents = normalHandler->tangents;
	tangents.assign(faces.size(), MiniMath::Vector3D(0.0f, 0.0f, 0.0f));
	ParallelFor(faces.size(), 65536, [&](size_t begin, size_t end)
	{
		for (size_t i = begin; i < end; i++)
		{
			Face& face = faces[i];
			const unsigned int tangentIndex = static_cast<unsigned int>(i);
			face.tangentIndex.clear();
			for (int j = 0; j < 3; j++)
			{
				face.tangentIndex.push_back(tangentIndex);
			}

			// Tangents need texture coordinates. Faces without them, such as
			// "f 1 2 3", keep a zero tangent.
			if (face.textureIndex.size() < 3)
			{
				continue;
			}

			// Calculate two vectors
			auto p1 = vertexHandler->vertices[face.vertexIndex[0]];
			auto p2 = vertexHandler->vertices[face.vertexIndex[1]];
			auto p3 = vertexHandler->vertices[face.vertexIndex[2]];
			auto e1 = static_cast<MiniMath::Vector3D>(p2 - p1);
			auto e2 = static_cast<MiniMath::Vector3D>(p3 - p1);

			// Calculate UV deltas
			auto uv1 = textureHandler->textureCoord[face.textureIndex[0]];
			auto uv2 = textureHandler->textureCoord[face.textureIndex[1]];
			auto uv3 = textureHandler->textureCoord[face.textureIndex[2]];
			auto deltaUv1 = uv2 - uv1;
			auto deltaUv2 = uv3 - uv1;

			float f = 1.0f / (deltaUv1.x * deltaUv2.y - deltaUv2.x * deltaUv1.y);
			MiniMath::Vector3D& tangent = tangents[i];
			tangent.x = f * (deltaUv2.y * e1.x - deltaUv1.y * e2.x);
			tangent.y = f * (deltaUv2.y * e1.y - deltaUv1.y * e2.y);
			tangent.z = f * (deltaUv2.y * e1.z - deltaUv1.y * e2.z);
		}
	});
}

void AssetSuite::ModelLoader::DumpToFile(std::string filename)
{
	std::ofstream file(filename);
	
	for (int i = 0; i < vertexHandler->vertices.size(); i++)
	{
		file << "v " << vertexHandler->vertices[i] << std::endl;
	}

	for (int i = 0; i < normalHandler->normals.size(); i++)
	{
		file << "vn " << normalHandler->normals[i] << std::endl;
	}

	for (int i = 0; i < faceHandler->faces.size(); i++)
	{
		file << "f " << faceHandler->faces[i] << std::endl;
	}

	file.close();
}

void AssetSuite::ModelLoader::ProcessLine(char* lineBuffer)
{
	char* first;
	char* next = NULL;

	std::vector<std::string> tokens;

	// Tokenize
	first = strtok_s(lineBuffer, " ", &next);

	if (!first)
	{
		return;
	}

	do
	{
		tokens.push_back(first);
	} while ((first = strtok_s(NULL, " ", &next)) != NULL);

	// Chain of responsibility
	Handler* current = vertexHandler;
	do
	{
		if (current->Condition(tokens))
		{
			current->Handle(tokens);
			break;
		}
		current = current->next;
	} while (current);
}

Face AssetSuite::ModelLoader::GetFace(unsigned int index)
{
	return faceHandler->faces[index];
}

MiniMath::Point3D AssetSuite::ModelLoader::GetVertex(unsigned int index)
{
	return vertexHandler->vertices[index];
}

MiniMath::Vector3D AssetSuite::ModelLoader::GetNormal(unsigned int index)
{
	return normalHandler->normals[index];
}

MiniMath::Vector3D AssetSuite::ModelLoader::GetTangent(unsigned int index)
{
	return normalHandler->tangents[index];
}

MiniMath::Point2D AssetSuite::ModelLoader::GetTextureCoord(unsigned int index)
{
	return textureHandler->textureCoord[index];
}

unsigned int AssetSuite::ModelLoader::GenNumOfFaces()
{
	return static_cast<unsigned int>(faceHandler->faces.size());
}

unsigned int AssetSuite::ModelLoader::GetGroupOffset(const std::string& key)
{
	return groupHandler->GetGroupOffset(key);
}

unsigned int AssetSuite::ModelLoader::GetGroupSize(const std::string& key)
{
	return groupHandler->GetGroupSize(key);
}

unsigned int AssetSuite::ModelLoader::GetNumOfGroups()
{
	return static_cast<unsigned int>(groupHandler->groupOffset.size());
}

bool AssetSuite::ModelLoader::HasGroup(const std::string& key)
{
	return groupHandler->HasGroup(key);
}

void AssetSuite::ModelLoader::Reset()
{
	// Chain of responsibility
	Handler* current = vertexHandler;
	do
	{
		current->Reset();
		current = current->next;
	} while (current);
}
