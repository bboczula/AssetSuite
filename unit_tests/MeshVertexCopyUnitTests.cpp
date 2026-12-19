#include <CppUnitTest.h>

#include <AssetSuite/AssetSuite.h>

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

// These tests use only the public 2.0 SDK surface and decode real Wavefront OBJ
// files. Copied vertex data is a non-indexed triangle list, three vertices per
// triangle, with 3 floats per position, normal and tangent and 2 per UV.
//   test_mesh.obj:      Blender export with CRLF line endings, two groups
//                       (TriangleOne_Mesh, TriangleTwo_Mesh), one textured
//                       triangle each
//   tangent_mesh_1.obj: one group (TriangleOne_Mesh), one textured triangle
//   submesh_copy.obj:   one ungrouped triangle, then Quad_Mesh (one quad),
//                       Empty_Mesh (no faces) and Side_Mesh (one triangle)
namespace MeshVertexCopyTests
{
	using Floats = std::vector<float>;

	constexpr AssetSuite::MeshAttributeFlags Position = AssetSuite::MeshAttributeFlags::Position;
	constexpr AssetSuite::MeshAttributeFlags Normal = AssetSuite::MeshAttributeFlags::Normal;
	constexpr AssetSuite::MeshAttributeFlags TexCoord = AssetSuite::MeshAttributeFlags::TexCoord;
	constexpr AssetSuite::MeshAttributeFlags Tangent = AssetSuite::MeshAttributeFlags::Tangent;

	struct ContextScope
	{
		AssetSuite::ContextHandle context = nullptr;

		ContextScope()
		{
			Assert::IsTrue(AssetSuite::Result::Success == AssetSuite::CreateContext(nullptr, &context));
		}

		~ContextScope()
		{
			AssetSuite::DestroyContext(&context);
		}
	};

	struct TemporaryObjFile
	{
		std::filesystem::path path;

		TemporaryObjFile(const char* name, const char* contents) : path(name)
		{
			std::ofstream file(path, std::ios::binary | std::ios::trunc);
			file << contents;
		}

		~TemporaryObjFile()
		{
			std::error_code error;
			std::filesystem::remove(path, error);
		}
	};

	AssetSuite::MeshHandle DecodeFile(AssetSuite::ContextHandle context, const char* path)
	{
		AssetSuite::MeshHandle mesh = nullptr;
		Assert::IsTrue(AssetSuite::Result::Success == AssetSuite::DecodeMeshFromFile(context, path, &mesh));
		Assert::IsNotNull(mesh);
		return mesh;
	}

	uint32_t FindSubmesh(AssetSuite::ContextHandle context, AssetSuite::MeshHandle mesh, const char* name)
	{
		uint32_t index = 0;
		Assert::IsTrue(AssetSuite::Result::Success == AssetSuite::FindMeshSubmesh(context, mesh, name, &index));
		return index;
	}

	uint64_t QuerySize(
		AssetSuite::ContextHandle context,
		AssetSuite::MeshHandle mesh,
		uint32_t submesh,
		AssetSuite::MeshAttributeFlags attribute)
	{
		uint64_t required = 0;
		Assert::IsTrue(AssetSuite::Result::ErrorOutputBufferTooSmall ==
			AssetSuite::CopyMeshVertices(context, mesh, submesh, attribute, nullptr, 0, &required));
		Assert::AreEqual(0ull, required % sizeof(float));
		return required;
	}

	Floats Copy(
		AssetSuite::ContextHandle context,
		AssetSuite::MeshHandle mesh,
		uint32_t submesh,
		AssetSuite::MeshAttributeFlags attribute)
	{
		const uint64_t required = QuerySize(context, mesh, submesh, attribute);
		Floats values(static_cast<size_t>(required / sizeof(float)));
		uint64_t written = 0;
		Assert::IsTrue(AssetSuite::Result::Success ==
			AssetSuite::CopyMeshVertices(context, mesh, submesh, attribute, values.data(), required, &written));
		Assert::AreEqual(required, written);
		return values;
	}

	void AssertFloats(const Floats& expected, const Floats& actual, const wchar_t* message)
	{
		Assert::AreEqual(expected.size(), actual.size(), message);
		for (size_t i = 0; i < expected.size(); ++i)
		{
			Assert::AreEqual(expected[i], actual[i], 1e-6f, message);
		}
	}

	void ReleaseMeshForCleanup(AssetSuite::ContextHandle context, AssetSuite::MeshHandle& mesh)
	{
		Assert::IsTrue(AssetSuite::Result::Success == AssetSuite::ReleaseMesh(context, &mesh));
		Assert::IsNull(mesh);
	}
	TEST_CLASS(FindMeshSubmeshTests)
	{
	public:
		TEST_METHOD(FindsGroupsByNameInCrlfObj)
		{
			ContextScope scope;
			AssetSuite::MeshHandle mesh = DecodeFile(scope.context, "test_mesh.obj");

			Assert::AreEqual(0u, FindSubmesh(scope.context, mesh, "TriangleOne_Mesh"));
			Assert::AreEqual(1u, FindSubmesh(scope.context, mesh, "TriangleTwo_Mesh"));

			ReleaseMeshForCleanup(scope.context, mesh);
		}

		TEST_METHOD(UngroupedTrianglesComeFirstAndEmptyGroupsAreSkipped)
		{
			ContextScope scope;
			AssetSuite::MeshHandle mesh = DecodeFile(scope.context, "submesh_copy.obj");

			AssetSuite::MeshDesc desc = {};
			Assert::IsTrue(AssetSuite::Result::Success == AssetSuite::GetMeshDesc(scope.context, mesh, &desc));
			Assert::AreEqual(3u, desc.submeshCount);

			// Index 0 is the ungrouped triangle, which has no name.
			Assert::AreEqual(1u, FindSubmesh(scope.context, mesh, "Quad_Mesh"));
			Assert::AreEqual(2u, FindSubmesh(scope.context, mesh, "Side_Mesh"));

			uint32_t index = 77;
			Assert::IsTrue(AssetSuite::Result::ErrorNotFound == AssetSuite::FindMeshSubmesh(scope.context, mesh, "Empty_Mesh", &index));
			Assert::AreEqual(77u, index, L"index is written only on success");

			ReleaseMeshForCleanup(scope.context, mesh);
		}

		TEST_METHOD(NamesAreCaseSensitiveAndMustMatchExactly)
		{
			ContextScope scope;
			AssetSuite::MeshHandle mesh = DecodeFile(scope.context, "test_mesh.obj");

			uint32_t index = 0;
			Assert::IsTrue(AssetSuite::Result::ErrorNotFound == AssetSuite::FindMeshSubmesh(scope.context, mesh, "triangleone_mesh", &index));
			Assert::IsTrue(AssetSuite::Result::ErrorNotFound == AssetSuite::FindMeshSubmesh(scope.context, mesh, "TriangleOne", &index));
			Assert::IsTrue(AssetSuite::Result::ErrorNotFound == AssetSuite::FindMeshSubmesh(scope.context, mesh, "Earth_Mesh", &index));

			ReleaseMeshForCleanup(scope.context, mesh);
		}

		TEST_METHOD(RejectsInvalidArgumentsAndHandles)
		{
			ContextScope scope;
			AssetSuite::MeshHandle mesh = DecodeFile(scope.context, "test_mesh.obj");
			uint32_t index = 0;

			Assert::IsTrue(AssetSuite::Result::ErrorInvalidContext == AssetSuite::FindMeshSubmesh(nullptr, mesh, "TriangleOne_Mesh", &index));
			Assert::IsTrue(AssetSuite::Result::ErrorInvalidHandle == AssetSuite::FindMeshSubmesh(scope.context, nullptr, "TriangleOne_Mesh", &index));
			Assert::IsTrue(AssetSuite::Result::ErrorInvalidArgument == AssetSuite::FindMeshSubmesh(scope.context, mesh, nullptr, &index));
			Assert::IsTrue(AssetSuite::Result::ErrorInvalidArgument == AssetSuite::FindMeshSubmesh(scope.context, mesh, "", &index));
			Assert::IsTrue(AssetSuite::Result::ErrorInvalidArgument == AssetSuite::FindMeshSubmesh(scope.context, mesh, "TriangleOne_Mesh", nullptr));

			ContextScope other;
			Assert::IsTrue(AssetSuite::Result::ErrorInvalidHandle == AssetSuite::FindMeshSubmesh(other.context, mesh, "TriangleOne_Mesh", &index));

			AssetSuite::MeshHandle released = mesh;
			ReleaseMeshForCleanup(scope.context, mesh);
			Assert::IsTrue(AssetSuite::Result::ErrorInvalidHandle == AssetSuite::FindMeshSubmesh(scope.context, released, "TriangleOne_Mesh", &index));
		}
	};

	TEST_CLASS(CopyMeshVerticesTests)
	{
	public:
		TEST_METHOD(CopiesBlenderGroupPositionsUvsAndNormals)
		{
			ContextScope scope;
			AssetSuite::MeshHandle mesh = DecodeFile(scope.context, "test_mesh.obj");
			const uint32_t submesh = FindSubmesh(scope.context, mesh, "TriangleTwo_Mesh");

			AssertFloats(
				{ -1.0f, 0.0f, -2.005714f, 1.0f, 0.0f, -2.005714f, -1.0f, 0.0f, -4.005713f },
				Copy(scope.context, mesh, submesh, Position),
				L"positions");
			AssertFloats(
				{ -2.0f, -2.0f, 3.0f, -2.0f, -2.0f, 3.0f },
				Copy(scope.context, mesh, submesh, TexCoord),
				L"texCoords");
			AssertFloats(
				{ 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f },
				Copy(scope.context, mesh, submesh, Normal),
				L"normals");

			ReleaseMeshForCleanup(scope.context, mesh);
		}

		TEST_METHOD(CopiesEachSubmeshOfAHandWrittenObj)
		{
			ContextScope scope;
			AssetSuite::MeshHandle mesh = DecodeFile(scope.context, "submesh_copy.obj");

			// Ungrouped triangle (1, 2, 3).
			AssertFloats({ 0, 0, 0, 1, 0, 0, 1, 1, 0 }, Copy(scope.context, mesh, 0, Position), L"ungrouped positions");
			AssertFloats({ 0, 0, 1, 0, 1, 1 }, Copy(scope.context, mesh, 0, TexCoord), L"ungrouped texCoords");
			AssertFloats({ 0, 0, 1, 0, 0, 1, 0, 0, 1 }, Copy(scope.context, mesh, 0, Normal), L"ungrouped normals");
			AssertFloats({ 1, 0, 0, 1, 0, 0, 1, 0, 0 }, Copy(scope.context, mesh, 0, Tangent), L"ungrouped tangents");

			// The quad (1, 2, 3, 4) becomes triangles (1, 2, 3) and (1, 3, 4).
			const uint32_t quad = FindSubmesh(scope.context, mesh, "Quad_Mesh");
			AssertFloats(
				{ 0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 0, 0, 1, 1, 0, 0, 1, 0 },
				Copy(scope.context, mesh, quad, Position),
				L"quad positions");
			AssertFloats(
				{ 0, 0, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1 },
				Copy(scope.context, mesh, quad, TexCoord),
				L"quad texCoords");
			AssertFloats(
				{ 0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1 },
				Copy(scope.context, mesh, quad, Normal),
				L"quad normals");
			AssertFloats(
				{ 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0 },
				Copy(scope.context, mesh, quad, Tangent),
				L"quad tangents");

			// Side triangle (1, 5, 2) in the y = 0 plane. Tangents are not
			// normalized: edge 1 -> 5 has length 2 along +z for a unit u step.
			const uint32_t side = FindSubmesh(scope.context, mesh, "Side_Mesh");
			AssertFloats({ 0, 0, 0, 0, 0, 2, 1, 0, 0 }, Copy(scope.context, mesh, side, Position), L"side positions");
			AssertFloats({ 0, 0, 1, 0, 1, 1 }, Copy(scope.context, mesh, side, TexCoord), L"side texCoords");
			AssertFloats({ 0, 1, 0, 0, 1, 0, 0, 1, 0 }, Copy(scope.context, mesh, side, Normal), L"side normals");
			AssertFloats({ 0, 0, 2, 0, 0, 2, 0, 0, 2 }, Copy(scope.context, mesh, side, Tangent), L"side tangents");

			ReleaseMeshForCleanup(scope.context, mesh);
		}

		TEST_METHOD(SubmeshSizesAddUpToTheMeshVertexCount)
		{
			ContextScope scope;
			AssetSuite::MeshHandle mesh = DecodeFile(scope.context, "submesh_copy.obj");
			AssetSuite::MeshDesc desc = {};
			Assert::IsTrue(AssetSuite::Result::Success == AssetSuite::GetMeshDesc(scope.context, mesh, &desc));

			uint64_t totalVertices = 0;
			for (uint32_t submesh = 0; submesh < desc.submeshCount; ++submesh)
			{
				const uint64_t positionBytes = QuerySize(scope.context, mesh, submesh, Position);
				const uint64_t vertices = positionBytes / (3 * sizeof(float));
				Assert::AreEqual(vertices * 3 * sizeof(float), positionBytes);
				Assert::AreEqual(vertices * 3 * sizeof(float), QuerySize(scope.context, mesh, submesh, Normal));
				Assert::AreEqual(vertices * 3 * sizeof(float), QuerySize(scope.context, mesh, submesh, Tangent));
				Assert::AreEqual(vertices * 2 * sizeof(float), QuerySize(scope.context, mesh, submesh, TexCoord));
				Assert::AreEqual(0ull, vertices % 3, L"whole triangles");
				totalVertices += vertices;
			}

			Assert::AreEqual(static_cast<uint64_t>(desc.vertexCount), totalVertices);

			ReleaseMeshForCleanup(scope.context, mesh);
		}

		TEST_METHOD(SizeQueryThenCopyFillsExactlyTheRequiredBytes)
		{
			ContextScope scope;
			AssetSuite::MeshHandle mesh = DecodeFile(scope.context, "submesh_copy.obj");
			const uint32_t quad = FindSubmesh(scope.context, mesh, "Quad_Mesh");

			uint64_t required = 0;
			Assert::IsTrue(AssetSuite::Result::ErrorOutputBufferTooSmall ==
				AssetSuite::CopyMeshVertices(scope.context, mesh, quad, TexCoord, nullptr, 0, &required));
			Assert::AreEqual(static_cast<uint64_t>(2 * 3 * 2 * sizeof(float)), required);

			// One spare float past the end must stay untouched.
			Floats buffer(static_cast<size_t>(required / sizeof(float)) + 1, -7.0f);
			uint64_t written = 0;
			Assert::IsTrue(AssetSuite::Result::Success ==
				AssetSuite::CopyMeshVertices(scope.context, mesh, quad, TexCoord, buffer.data(), buffer.size() * sizeof(float), &written));
			Assert::AreEqual(required, written);
			Assert::AreEqual(-7.0f, buffer.back());

			ReleaseMeshForCleanup(scope.context, mesh);
		}

		TEST_METHOD(TooSmallBufferReportsRequiredSizeAndWritesNothing)
		{
			ContextScope scope;
			AssetSuite::MeshHandle mesh = DecodeFile(scope.context, "test_mesh.obj");

			Floats buffer(8, -7.0f);
			uint64_t required = 0;
			Assert::IsTrue(AssetSuite::Result::ErrorOutputBufferTooSmall ==
				AssetSuite::CopyMeshVertices(scope.context, mesh, 0, Position, buffer.data(), buffer.size() * sizeof(float), &required));
			Assert::AreEqual(static_cast<uint64_t>(9 * sizeof(float)), required);
			for (float value : buffer)
			{
				Assert::AreEqual(-7.0f, value);
			}

			// outByteCount is optional.
			Assert::IsTrue(AssetSuite::Result::ErrorOutputBufferTooSmall ==
				AssetSuite::CopyMeshVertices(scope.context, mesh, 0, Position, buffer.data(), buffer.size() * sizeof(float), nullptr));

			ReleaseMeshForCleanup(scope.context, mesh);
		}

		TEST_METHOD(GeneratedNormalsAreCopiedAndMissingUvsAreUnsupported)
		{
			TemporaryObjFile file(
				"mesh_copy_no_uv.obj",
				"v 0 0 0\n"
				"v 1 0 0\n"
				"v 0 1 0\n"
				"g Plain_Mesh\n"
				"f 1 2 3\n");
			ContextScope scope;
			AssetSuite::MeshHandle mesh = DecodeFile(scope.context, file.path.string().c_str());
			const uint32_t submesh = FindSubmesh(scope.context, mesh, "Plain_Mesh");

			AssertFloats({ 0, 0, 1, 0, 0, 1, 0, 0, 1 }, Copy(scope.context, mesh, submesh, Normal), L"generated normals");

			uint64_t byteCount = 123;
			Assert::IsTrue(AssetSuite::Result::ErrorUnsupportedFormat ==
				AssetSuite::CopyMeshVertices(scope.context, mesh, submesh, TexCoord, nullptr, 0, &byteCount));
			Assert::AreEqual(0ull, byteCount);
			Assert::IsTrue(AssetSuite::Result::ErrorUnsupportedFormat ==
				AssetSuite::CopyMeshVertices(scope.context, mesh, submesh, Tangent, nullptr, 0, &byteCount));

			ReleaseMeshForCleanup(scope.context, mesh);
		}

		TEST_METHOD(FacesWithoutNormalIndicesGetFlatNormalsWhenTheFileHasNormals)
		{
			TemporaryObjFile file(
				"mesh_copy_mixed_normals.obj",
				"v 0 0 0\n"
				"v 1 0 0\n"
				"v 0 1 0\n"
				"vn 1 0 0\n"
				"f 1//1 2//1 3//1\n"
				"f 1 3 2\n");
			ContextScope scope;
			AssetSuite::MeshHandle mesh = DecodeFile(scope.context, file.path.string().c_str());

			AssertFloats(
				{ 1, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, -1, 0, 0, -1, 0, 0, -1 },
				Copy(scope.context, mesh, 0, Normal),
				L"file normals, then a flat normal");

			ReleaseMeshForCleanup(scope.context, mesh);
		}

		TEST_METHOD(CopiedDataSurvivesDecodingAnotherMeshInTheSameContext)
		{
			ContextScope scope;
			AssetSuite::MeshHandle first = DecodeFile(scope.context, "test_mesh.obj");
			AssetSuite::MeshHandle second = DecodeFile(scope.context, "submesh_copy.obj");

			AssertFloats(
				{ -1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, -1.0f, 0.0f, -1.0f },
				Copy(scope.context, first, FindSubmesh(scope.context, first, "TriangleOne_Mesh"), Position),
				L"first mesh positions");
			AssertFloats({ 0, 0, 0, 0, 0, 2, 1, 0, 0 }, Copy(scope.context, second, 2, Position), L"second mesh positions");

			ReleaseMeshForCleanup(scope.context, second);
			ReleaseMeshForCleanup(scope.context, first);
		}

		TEST_METHOD(DecodedFromBlobCopiesTheSameData)
		{
			ContextScope scope;
			AssetSuite::BlobHandle blob = nullptr;
			AssetSuite::MeshHandle mesh = nullptr;
			Assert::IsTrue(AssetSuite::Result::Success == AssetSuite::LoadFile(scope.context, "tangent_mesh_1.obj", &blob));
			Assert::IsTrue(AssetSuite::Result::Success == AssetSuite::DecodeMesh(scope.context, blob, &mesh));
			Assert::IsTrue(AssetSuite::Result::Success == AssetSuite::ReleaseBlob(scope.context, &blob));

			const uint32_t submesh = FindSubmesh(scope.context, mesh, "TriangleOne_Mesh");
			AssertFloats({ 1, 3, 0, 2, 1, 0, 1, 1, 0 }, Copy(scope.context, mesh, submesh, Position), L"positions");
			AssertFloats({ 0.25f, 0, 0.75f, 1, 0.25f, 1 }, Copy(scope.context, mesh, submesh, TexCoord), L"texCoords");
			AssertFloats({ 0, 0, 1, 0, 0, 1, 0, 0, 1 }, Copy(scope.context, mesh, submesh, Normal), L"normals");
			AssertFloats({ 2, 0, 0, 2, 0, 0, 2, 0, 0 }, Copy(scope.context, mesh, submesh, Tangent), L"tangents");

			ReleaseMeshForCleanup(scope.context, mesh);
		}

		TEST_METHOD(RejectsInvalidArgumentsAndHandles)
		{
			ContextScope scope;
			AssetSuite::MeshHandle mesh = DecodeFile(scope.context, "submesh_copy.obj");
			Floats buffer(64);
			const uint64_t size = buffer.size() * sizeof(float);
			uint64_t byteCount = 123;

			Assert::IsTrue(AssetSuite::Result::ErrorInvalidContext ==
				AssetSuite::CopyMeshVertices(nullptr, mesh, 0, Position, buffer.data(), size, &byteCount));
			Assert::AreEqual(0ull, byteCount);
			Assert::IsTrue(AssetSuite::Result::ErrorInvalidHandle ==
				AssetSuite::CopyMeshVertices(scope.context, nullptr, 0, Position, buffer.data(), size, &byteCount));

			const AssetSuite::MeshAttributeFlags invalidAttributes[] = {
				AssetSuite::MeshAttributeFlags::None,
				AssetSuite::MeshAttributeFlags::Index,
				static_cast<AssetSuite::MeshAttributeFlags>(
					static_cast<uint32_t>(Position) | static_cast<uint32_t>(Normal)),
				static_cast<AssetSuite::MeshAttributeFlags>(1u << 20)
			};
			for (AssetSuite::MeshAttributeFlags attribute : invalidAttributes)
			{
				byteCount = 123;
				Assert::IsTrue(AssetSuite::Result::ErrorInvalidArgument ==
					AssetSuite::CopyMeshVertices(scope.context, mesh, 0, attribute, buffer.data(), size, &byteCount));
				Assert::AreEqual(0ull, byteCount);
			}

			Assert::IsTrue(AssetSuite::Result::ErrorInvalidArgument ==
				AssetSuite::CopyMeshVertices(scope.context, mesh, 3, Position, buffer.data(), size, &byteCount));
			Assert::IsTrue(AssetSuite::Result::ErrorInvalidArgument ==
				AssetSuite::CopyMeshVertices(scope.context, mesh, 0, Position, nullptr, size, &byteCount));

			ContextScope other;
			Assert::IsTrue(AssetSuite::Result::ErrorInvalidHandle ==
				AssetSuite::CopyMeshVertices(other.context, mesh, 0, Position, buffer.data(), size, &byteCount));

			AssetSuite::MeshHandle released = mesh;
			ReleaseMeshForCleanup(scope.context, mesh);
			Assert::IsTrue(AssetSuite::Result::ErrorInvalidHandle ==
				AssetSuite::CopyMeshVertices(scope.context, released, 0, Position, buffer.data(), size, &byteCount));
		}

		TEST_METHOD(MeshWithoutFacesHasNoSubmeshToCopy)
		{
			ContextScope scope;
			AssetSuite::MeshHandle mesh = DecodeFile(scope.context, "wavefront_sample.obj");

			uint64_t byteCount = 0;
			Assert::IsTrue(AssetSuite::Result::ErrorInvalidArgument ==
				AssetSuite::CopyMeshVertices(scope.context, mesh, 0, Position, nullptr, 0, &byteCount));

			ReleaseMeshForCleanup(scope.context, mesh);
		}
	};

	TEST_CLASS(MalformedFaceTests)
	{
	public:
		TEST_METHOD(FaceReferencingAMissingVertexIsMalformed)
		{
			AssertMalformed(
				"mesh_copy_missing_vertex.obj",
				"v 0 0 0\n"
				"v 1 0 0\n"
				"v 0 1 0\n"
				"f 1 2 9\n");
		}

		TEST_METHOD(FaceReferencingAMissingUvOrNormalIsMalformed)
		{
			AssertMalformed(
				"mesh_copy_missing_uv.obj",
				"v 0 0 0\n"
				"v 1 0 0\n"
				"v 0 1 0\n"
				"vt 0 0\n"
				"f 1/1 2/1 3/2\n");
			AssertMalformed(
				"mesh_copy_missing_normal.obj",
				"v 0 0 0\n"
				"v 1 0 0\n"
				"v 0 1 0\n"
				"vn 0 0 1\n"
				"f 1//1 2//1 3//4\n");
		}

		TEST_METHOD(NonNumericCoordinateIsMalformed)
		{
			AssertMalformed(
				"mesh_copy_bad_number.obj",
				"v 0 0 zero\n"
				"v 1 0 0\n"
				"v 0 1 0\n"
				"f 1 2 3\n");
		}

	private:
		static void AssertMalformed(const char* name, const char* contents)
		{
			TemporaryObjFile file(name, contents);
			ContextScope scope;
			AssetSuite::MeshHandle mesh = nullptr;
			Assert::IsTrue(AssetSuite::Result::ErrorMalformedData ==
				AssetSuite::DecodeMeshFromFile(scope.context, file.path.string().c_str(), &mesh));
			Assert::IsNull(mesh);
		}
	};
}
