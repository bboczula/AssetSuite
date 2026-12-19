#include <CppUnitTest.h>

#include <AssetSuite/AssetSuite.h>

#include <cstdint>
#include <string>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

// GetMeshSubmeshName through the public 2.0 SDK surface.
//   submesh_copy.obj: one ungrouped triangle, then Quad_Mesh (one quad),
//                     Empty_Mesh (no faces) and Side_Mesh (one triangle)
//   test_mesh.obj:    Blender export with CRLF line endings, two groups
namespace MeshSubmeshNameTests
{
	struct Scope
	{
		AssetSuite::ContextHandle context = nullptr;
		AssetSuite::MeshHandle mesh = nullptr;

		explicit Scope(const char* path)
		{
			Assert::IsTrue(AssetSuite::Result::Success == AssetSuite::CreateContext(nullptr, &context));
			Assert::IsTrue(AssetSuite::Result::Success == AssetSuite::DecodeMeshFromFile(context, path, &mesh));
		}

		~Scope()
		{
			if (mesh)
			{
				AssetSuite::ReleaseMesh(context, &mesh);
			}
			AssetSuite::DestroyContext(&context);
		}

		uint32_t SubmeshCount() const
		{
			AssetSuite::MeshDesc desc = {};
			Assert::IsTrue(AssetSuite::Result::Success == AssetSuite::GetMeshDesc(context, mesh, &desc));
			return desc.submeshCount;
		}

		std::string Name(uint32_t index) const
		{
			uint64_t size = 0;
			Assert::IsTrue(AssetSuite::Result::ErrorOutputBufferTooSmall ==
				AssetSuite::GetMeshSubmeshName(context, mesh, index, nullptr, 0, &size));
			Assert::IsTrue(size >= 1);

			std::vector<char> buffer(static_cast<size_t>(size), 'x');
			uint64_t written = 0;
			Assert::IsTrue(AssetSuite::Result::Success ==
				AssetSuite::GetMeshSubmeshName(context, mesh, index, buffer.data(), buffer.size(), &written));
			Assert::AreEqual(size, written);
			Assert::AreEqual('\0', buffer.back());
			return std::string(buffer.data());
		}
	};

	TEST_CLASS(GetMeshSubmeshNameTests)
	{
	public:
		TEST_METHOD(ListsEverySubmeshInFileOrder)
		{
			Scope scope("submesh_copy.obj");

			Assert::AreEqual(3u, scope.SubmeshCount());
			Assert::AreEqual(std::string(""), scope.Name(0));
			Assert::AreEqual(std::string("Quad_Mesh"), scope.Name(1));
			Assert::AreEqual(std::string("Side_Mesh"), scope.Name(2));
		}

		TEST_METHOD(NamesHaveNoTrailingCarriageReturn)
		{
			Scope scope("test_mesh.obj");

			Assert::AreEqual(2u, scope.SubmeshCount());
			Assert::AreEqual(std::string("TriangleOne_Mesh"), scope.Name(0));
			Assert::AreEqual(std::string("TriangleTwo_Mesh"), scope.Name(1));
		}

		TEST_METHOD(ListedNamesAreFoundByFindMeshSubmesh)
		{
			Scope scope("submesh_copy.obj");

			for (uint32_t index = 1; index < scope.SubmeshCount(); ++index)
			{
				uint32_t found = 99;
				const std::string name = scope.Name(index);
				Assert::IsTrue(AssetSuite::Result::Success ==
					AssetSuite::FindMeshSubmesh(scope.context, scope.mesh, name.c_str(), &found));
				Assert::AreEqual(index, found);
			}
		}

		TEST_METHOD(SizeQueryIncludesTheTerminator)
		{
			Scope scope("submesh_copy.obj");

			uint64_t size = 0;
			Assert::IsTrue(AssetSuite::Result::ErrorOutputBufferTooSmall ==
				AssetSuite::GetMeshSubmeshName(scope.context, scope.mesh, 1, nullptr, 0, &size));
			Assert::AreEqual(static_cast<uint64_t>(sizeof("Quad_Mesh")), size);

			size = 0;
			Assert::IsTrue(AssetSuite::Result::ErrorOutputBufferTooSmall ==
				AssetSuite::GetMeshSubmeshName(scope.context, scope.mesh, 0, nullptr, 0, &size));
			Assert::AreEqual(static_cast<uint64_t>(1), size);
		}

		TEST_METHOD(TooSmallBufferIsLeftUntouched)
		{
			Scope scope("submesh_copy.obj");

			char buffer[4] = { 'a', 'b', 'c', 'd' };
			uint64_t size = 0;
			Assert::IsTrue(AssetSuite::Result::ErrorOutputBufferTooSmall ==
				AssetSuite::GetMeshSubmeshName(scope.context, scope.mesh, 1, buffer, sizeof(buffer), &size));
			Assert::AreEqual(static_cast<uint64_t>(sizeof("Quad_Mesh")), size);
			Assert::AreEqual(std::string("abcd"), std::string(buffer, sizeof(buffer)));
		}

		TEST_METHOD(RejectsInvalidInput)
		{
			Scope scope("submesh_copy.obj");
			char buffer[32] = {};
			uint64_t size = 7;

			Assert::IsTrue(AssetSuite::Result::ErrorInvalidContext ==
				AssetSuite::GetMeshSubmeshName(nullptr, scope.mesh, 0, buffer, sizeof(buffer), &size));
			Assert::AreEqual(static_cast<uint64_t>(0), size);

			size = 7;
			Assert::IsTrue(AssetSuite::Result::ErrorInvalidHandle ==
				AssetSuite::GetMeshSubmeshName(scope.context, nullptr, 0, buffer, sizeof(buffer), &size));
			Assert::AreEqual(static_cast<uint64_t>(0), size);

			Assert::IsTrue(AssetSuite::Result::ErrorInvalidArgument ==
				AssetSuite::GetMeshSubmeshName(scope.context, scope.mesh, scope.SubmeshCount(), buffer, sizeof(buffer), &size));
			Assert::IsTrue(AssetSuite::Result::ErrorInvalidArgument ==
				AssetSuite::GetMeshSubmeshName(scope.context, scope.mesh, 0, nullptr, sizeof(buffer), &size));

			// outByteCount is optional.
			Assert::IsTrue(AssetSuite::Result::Success ==
				AssetSuite::GetMeshSubmeshName(scope.context, scope.mesh, 2, buffer, sizeof(buffer), nullptr));
			Assert::AreEqual(std::string("Side_Mesh"), std::string(buffer));
		}

		TEST_METHOD(ReleasedMeshIsRejected)
		{
			AssetSuite::ContextHandle context = nullptr;
			AssetSuite::MeshHandle mesh = nullptr;
			Assert::IsTrue(AssetSuite::Result::Success == AssetSuite::CreateContext(nullptr, &context));
			Assert::IsTrue(AssetSuite::Result::Success == AssetSuite::DecodeMeshFromFile(context, "submesh_copy.obj", &mesh));
			AssetSuite::MeshHandle stale = mesh;
			Assert::IsTrue(AssetSuite::Result::Success == AssetSuite::ReleaseMesh(context, &mesh));

			char buffer[32] = {};
			Assert::IsTrue(AssetSuite::Result::ErrorInvalidHandle ==
				AssetSuite::GetMeshSubmeshName(context, stale, 0, buffer, sizeof(buffer), nullptr));
			AssetSuite::DestroyContext(&context);
		}
	};
}
