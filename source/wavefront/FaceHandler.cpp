#include "pch.h"

#include "FaceHandler.h"

bool FaceHandler::Condition(const std::vector<std::string>& tokens)
{
	return (tokens[0].compare("f") == 0);
}

void FaceHandler::Handle(const std::vector<std::string>& tokens)
{
	// Each corner is "v", "v/vt", "v//vn" or "v/vt/vn" with 1-based indices.
	struct Corner
	{
		unsigned int vertex = 0;
		unsigned int texture = 0;
		unsigned int normal = 0;
		bool hasTexture = false;
		bool hasNormal = false;
	};
	std::vector<Corner> corners;
	for (size_t i = 1; i < tokens.size(); i++)
	{
		const std::string& token = tokens[i];
		const size_t firstSlash = token.find('/');
		Corner corner;
		corner.vertex = std::stoi(token.substr(0, firstSlash)) - 1;
		if (firstSlash != std::string::npos)
		{
			const size_t secondSlash = token.find('/', firstSlash + 1);
			const std::string texture = token.substr(firstSlash + 1,
				secondSlash == std::string::npos ? std::string::npos : secondSlash - firstSlash - 1);
			if (!texture.empty())
			{
				corner.texture = std::stoi(texture) - 1;
				corner.hasTexture = true;
			}
			if (secondSlash != std::string::npos)
			{
				corner.normal = std::stoi(token.substr(secondSlash + 1)) - 1;
				corner.hasNormal = true;
			}
		}
		corners.push_back(corner);
	}

	// Split polygons into a fan of triangles: (0, 1, 2), (0, 2, 3), ...
	// A face with fewer than three corners is kept as it is, so the decoder
	// can reject it.
	const size_t triangles = corners.size() >= 3 ? corners.size() - 2 : 1;
	for (size_t t = 0; t < triangles; t++)
	{
		Face face;
		const size_t order[3] = { 0, t + 1, t + 2 };
		for (size_t index : order)
		{
			if (index >= corners.size())
			{
				continue;
			}
			const Corner& corner = corners[index];
			face.vertexIndex.push_back(corner.vertex);
			if (corner.hasTexture)
			{
				face.textureIndex.push_back(corner.texture);
			}
			if (corner.hasNormal)
			{
				face.normalIndex.push_back(corner.normal);
			}
		}
		faces.push_back(face);
	}
}

void FaceHandler::Reset()
{
	faces.clear();
}