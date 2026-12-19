#pragma once

#include <string>
#include <fstream>
#include <sstream>
#include <vector>

#include "../common/MeshDecoder.h"
#include "../common/MeshGeometry.h"

#include "Handler.h"
#include "VertexHandler.h"
#include "NormalHandler.h"
#include "FaceHandler.h"
#include "GroupHandler.h"
#include "TextureHandler.h"
#include "DefaultHandler.h"
#include "MiniMath.h"

namespace AssetSuite
{
	class ModelLoader : public MeshDecoder
	{
	public:
		ModelLoader();
		~ModelLoader();
		bool Decode(std::vector<BYTE>& output, BYTE* buffer, MeshDescriptor& descriptor);
		bool ExportGeometry(MeshGeometry& geometry) const override;
		void GenerateNormals();
		void GenerateTangents();
		void DumpToFile(std::string filename);
		void ProcessLine(char* lineBuffer);
		Face GetFace(unsigned int index);
		MiniMath::Point3D GetVertex(unsigned int index);
		MiniMath::Vector3D GetNormal(unsigned int index);
		MiniMath::Vector3D GetTangent(unsigned int index);
		MiniMath::Point2D GetTextureCoord(unsigned int index);
		unsigned int GenNumOfFaces();
		unsigned int GetGroupOffset(const std::string& key);
		unsigned int GetGroupSize(const std::string& key);
		unsigned int GetNumOfGroups();
		bool HasGroup(const std::string& key);
		void Reset();
	private:
		bool HasValidFaceIndices() const;
		std::vector<MeshSubmeshRange> BuildSubmeshRanges() const;
		void FillDescriptor(MeshDescriptor& descriptor) const;
		VertexHandler* vertexHandler;
		NormalHandler* normalHandler;
		FaceHandler* faceHandler;
		GroupHandler* groupHandler;
		TextureHandler* textureHandler;
		DefaultHandler* defaultHandler;
		std::string currentFile;
	};
}