#include "pch.h"

#include "ModelLoader.h"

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

bool AssetSuite::ModelLoader::Decode(std::vector<BYTE>& output, BYTE* buffer, MeshDescriptor& descriptor)
{
	// Need to reset buffers
	Reset();

	std::stringstream ss;
	ss << buffer;
	std::string line;
	while (std::getline(ss, line))
	{
		ProcessLine((char*)line.c_str());
	}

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
	geometry.positions.reserve(numOfVertices * 3);
	geometry.normals.reserve(numOfVertices * 3);
	if (descriptor.hasTexCoords)
	{
		geometry.texCoords.reserve(numOfVertices * 2);
	}
	if (descriptor.hasTangents)
	{
		geometry.tangents.reserve(numOfVertices * 3);
	}

	const auto& vertices = vertexHandler->vertices;
	const auto& normals = normalHandler->normals;
	const auto& tangents = normalHandler->tangents;
	const auto& texCoords = textureHandler->textureCoord;
	for (const auto& face : faceHandler->faces)
	{
		if (face.vertexIndex.size() < 3)
		{
			return false;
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
			const auto& position = vertices[face.vertexIndex[corner]];
			geometry.positions.push_back(position.x);
			geometry.positions.push_back(position.y);
			geometry.positions.push_back(position.z);

			if (hasFaceNormals && face.normalIndex[corner] >= normals.size())
			{
				return false;
			}
			const MiniMath::Vector3D normal = hasFaceNormals ? normals[face.normalIndex[corner]] : flatNormal;
			geometry.normals.push_back(normal.x);
			geometry.normals.push_back(normal.y);
			geometry.normals.push_back(normal.z);

			if (descriptor.hasTexCoords)
			{
				const auto& texCoord = texCoords[face.textureIndex[corner]];
				geometry.texCoords.push_back(texCoord.x);
				geometry.texCoords.push_back(texCoord.y);
			}

			if (descriptor.hasTangents)
			{
				if (corner >= face.tangentIndex.size() || face.tangentIndex[corner] >= tangents.size())
				{
					return false;
				}
				const auto& tangent = tangents[face.tangentIndex[corner]];
				geometry.tangents.push_back(tangent.x);
				geometry.tangents.push_back(tangent.y);
				geometry.tangents.push_back(tangent.z);
			}
		}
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
	unsigned int tangentIndicesCount = 0;
	// Generate Normals
	for (unsigned int i = 0; i < faceHandler->faces.size(); i++)
	{
		// Tangents need texture coordinates. Faces without them, such as
		// "f 1 2 3", get a zero tangent instead of reading past textureIndex.
		if (faceHandler->faces[i].textureIndex.size() < 3)
		{
			normalHandler->tangents.push_back(MiniMath::Vector3D(0.0f, 0.0f, 0.0f));
			for (int j = 0; j < 3; j++)
			{
				faceHandler->faces[i].tangentIndex.push_back(tangentIndicesCount);
			}
			tangentIndicesCount++;
			continue;
		}

		// Assemble vertices for particular face
		auto p1 = vertexHandler->GetVertexAt(faceHandler->faces[i].vertexIndex[0]);
		auto p2 = vertexHandler->GetVertexAt(faceHandler->faces[i].vertexIndex[1]);
		auto p3 = vertexHandler->GetVertexAt(faceHandler->faces[i].vertexIndex[2]);

		// Calculate two vectors
		auto e1 = static_cast<MiniMath::Vector3D>(p2 - p1);
		auto e2 = static_cast<MiniMath::Vector3D>(p3 - p1);

		// Assemble UVs
		auto uv1 = textureHandler->GetTextureCoordAt(faceHandler->faces[i].textureIndex[0]);
		auto uv2 = textureHandler->GetTextureCoordAt(faceHandler->faces[i].textureIndex[1]);
		auto uv3 = textureHandler->GetTextureCoordAt(faceHandler->faces[i].textureIndex[2]);

		// Calculate UV deltas
		auto deltaUv1 = uv2 - uv1;
		auto deltaUv2 = uv3 - uv1;

		// Calculate tangents
		float f = 1.0f / (deltaUv1.x * deltaUv2.y - deltaUv2.x * deltaUv1.y);

		MiniMath::Vector3D tangent(0.0f, 0.0f, 0.0f);
		tangent.x = f * (deltaUv2.y * e1.x - deltaUv1.y * e2.x);
		tangent.y = f * (deltaUv2.y * e1.y - deltaUv1.y * e2.y);
		tangent.z = f * (deltaUv2.y * e1.z - deltaUv1.y * e2.z);

		// Push the tangent to the tangent heap
		normalHandler->tangents.push_back(tangent);

		// Now push to the normal
		for (int j = 0; j < 3; j++)
		{
			faceHandler->faces[i].tangentIndex.push_back(tangentIndicesCount);
		}
		tangentIndicesCount++;
	}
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
