#include <CppUnitTest.h>

#include <AssetSuite/AssetSuite.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

// These tests use only the public 2.0 SDK surface and decode real Wavefront OBJ
// files. Decoded meshes are non-indexed triangle lists, so vertexCount and
// indexCount are both three per triangle.
//   test_mesh.obj:      two groups, one textured triangle each
//   tangent_mesh_1.obj: one group, one textured triangle
namespace MeshDescTests
{
	constexpr uint32_t PositionFlag = static_cast<uint32_t>(AssetSuite::MeshAttributeFlags::Position);
	constexpr uint32_t NormalFlag = static_cast<uint32_t>(AssetSuite::MeshAttributeFlags::Normal);
	constexpr uint32_t TangentFlag = static_cast<uint32_t>(AssetSuite::MeshAttributeFlags::Tangent);
	constexpr uint32_t TexCoordFlag = static_cast<uint32_t>(AssetSuite::MeshAttributeFlags::TexCoord);
	constexpr uint32_t TexturedMeshFlags = PositionFlag | NormalFlag | TangentFlag | TexCoordFlag;

	TEST_CLASS(GetMeshDescTests)
	{
	public:
		TEST_METHOD(TwoGroupObjReportsTwoTrianglesAndTwoSubmeshes)
		{
			ContextScope scope;
			AssetSuite::MeshHandle mesh = DecodeFile(scope.context, "test_mesh.obj");

			AssertMeshDesc(scope.context, mesh, 2, 2, TexturedMeshFlags);

			ReleaseMeshForCleanup(scope.context, mesh);
		}

		TEST_METHOD(SingleTriangleObjDecodedFromBlobReportsOneSubmesh)
		{
			ContextScope scope;
			AssetSuite::BlobHandle blob = nullptr;
			AssetSuite::MeshHandle mesh = nullptr;
			Assert::IsTrue(AssetSuite::Result::Success == AssetSuite::LoadFile(scope.context, "tangent_mesh_1.obj", &blob));
			Assert::IsTrue(AssetSuite::Result::Success == AssetSuite::DecodeMesh(scope.context, blob, &mesh));

			AssertMeshDesc(scope.context, mesh, 1, 1, TexturedMeshFlags);

			ReleaseMeshForCleanup(scope.context, mesh);
			Assert::IsTrue(AssetSuite::Result::Success == AssetSuite::ReleaseBlob(scope.context, &blob));
		}

		TEST_METHOD(DescriptorsDoNotCarryOverBetweenDecodesInOneContext)
		{
			ContextScope scope;
			AssetSuite::MeshHandle first = DecodeFile(scope.context, "test_mesh.obj");
			AssetSuite::MeshHandle second = DecodeFile(scope.context, "tangent_mesh_1.obj");

			AssertMeshDesc(scope.context, first, 2, 2, TexturedMeshFlags);
			AssertMeshDesc(scope.context, second, 1, 1, TexturedMeshFlags);

			ReleaseMeshForCleanup(scope.context, second);
			ReleaseMeshForCleanup(scope.context, first);
		}

		TEST_METHOD(QuadsAreTriangulatedAndUngroupedFacesFormASubmesh)
		{
			// One ungrouped triangle, an empty group, then a group with one
			// quad. No texture coordinates or normals are in the file, so
			// normals are generated and there are no UVs or tangents.
			TemporaryObjFile file(
				"mesh_desc_quad_no_uv.obj",
				"v 0 0 0\n"
				"v 1 0 0\n"
				"v 1 1 0\n"
				"v 0 1 0\n"
				"f 1 2 3\n"
				"g Empty\n"
				"g Quad\n"
				"f 1 2 3 4\n");
			ContextScope scope;
			AssetSuite::MeshHandle mesh = DecodeFile(scope.context, file.path.string().c_str());

			AssertMeshDesc(scope.context, mesh, 3, 2, PositionFlag | NormalFlag);

			ReleaseMeshForCleanup(scope.context, mesh);
		}

		TEST_METHOD(ObjWithoutFacesReportsAnEmptyMesh)
		{
			ContextScope scope;
			AssetSuite::MeshHandle mesh = DecodeFile(scope.context, "wavefront_sample.obj");

			AssertMeshDesc(scope.context, mesh, 0, 0, 0);

			ReleaseMeshForCleanup(scope.context, mesh);
		}

	private:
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

		static AssetSuite::MeshHandle DecodeFile(AssetSuite::ContextHandle context, const char* path)
		{
			AssetSuite::MeshHandle mesh = nullptr;
			Assert::IsTrue(AssetSuite::Result::Success == AssetSuite::DecodeMeshFromFile(context, path, &mesh));
			Assert::IsNotNull(mesh);
			return mesh;
		}

		static void AssertMeshDesc(
			AssetSuite::ContextHandle context,
			AssetSuite::MeshHandle mesh,
			uint32_t triangleCount,
			uint32_t submeshCount,
			uint32_t attributeFlags)
		{
			AssetSuite::MeshDesc desc = {};
			Assert::IsTrue(AssetSuite::Result::Success == AssetSuite::GetMeshDesc(context, mesh, &desc));
			Assert::AreEqual(static_cast<uint32_t>(sizeof(AssetSuite::MeshDesc)), desc.structSize);
			Assert::AreEqual(triangleCount * 3, desc.vertexCount, L"vertexCount");
			Assert::AreEqual(triangleCount * 3, desc.indexCount, L"indexCount");
			Assert::AreEqual(submeshCount, desc.submeshCount, L"submeshCount");
			Assert::AreEqual(attributeFlags, desc.attributeFlags, L"attributeFlags");
		}

		static void ReleaseMeshForCleanup(AssetSuite::ContextHandle context, AssetSuite::MeshHandle mesh)
		{
			Assert::IsTrue(AssetSuite::Result::Success == AssetSuite::ReleaseMesh(context, &mesh));
			Assert::IsNull(mesh);
		}
	};
}
