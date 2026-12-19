// AssetSuite 2.0 SDK demo.
//
// This program uses only the installed public header <AssetSuite/AssetSuite.h>,
// the same way an engine or tool would. It decodes an image and copies its
// pixels into a caller-owned buffer, writes them out as a PPM file, then
// decodes a Wavefront OBJ mesh, finds a submesh by name and copies its vertex
// attributes into caller-owned float arrays.
//
// Usage: DemoApplication [image] [mesh] [submesh]
// Defaults: girl_with_pearl_earring.bmp test_mesh.obj TriangleOne_Mesh

#include <AssetSuite/AssetSuite.h>

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace
{
	const char* DEFAULT_IMAGE = "girl_with_pearl_earring.bmp";
	const char* DEFAULT_MESH = "test_mesh.obj";
	const char* DEFAULT_SUBMESH = "TriangleOne_Mesh";
	const char* OUTPUT_IMAGE = "output.ppm";

	// The sample assets sit next to the executable. Look in the working
	// directory first, then next to the executable, so the demo works both
	// from its own folder and when a debugger starts it somewhere else.
	std::string DefaultAssetPath(const char* executablePath, const char* fileName)
	{
		std::error_code error;
		if (std::filesystem::exists(fileName, error) || !executablePath)
		{
			return fileName;
		}

		const std::filesystem::path besideExecutable =
			std::filesystem::path(executablePath).parent_path() / fileName;
		if (std::filesystem::exists(besideExecutable, error))
		{
			return besideExecutable.string();
		}
		return fileName;
	}

	const char* LogLevelName(AssetSuite::LogLevel level)
	{
		switch (level)
		{
		case AssetSuite::LogLevel::Trace: return "trace";
		case AssetSuite::LogLevel::Debug: return "debug";
		case AssetSuite::LogLevel::Info: return "info";
		case AssetSuite::LogLevel::Warning: return "warning";
		case AssetSuite::LogLevel::Error: return "error";
		case AssetSuite::LogLevel::Fatal: return "fatal";
		default: return "?";
		}
	}

	void OnLog(AssetSuite::LogLevel level, const char* message, void* userData)
	{
		(void)userData;
		std::printf("  [AssetSuite %s] %s\n", LogLevelName(level), message);
	}

	bool Check(AssetSuite::Result result, const char* what)
	{
		if (result == AssetSuite::Result::Success)
		{
			return true;
		}

		std::printf("%s failed: %s\n", what, AssetSuite::GetResultString(result));
		return false;
	}

	// Writes tightly packed RGB8 pixels as a binary PPM (P6) file.
	bool WritePpm(const char* path, const std::vector<uint8_t>& rgb, uint32_t width, uint32_t height)
	{
		FILE* file = nullptr;
		if (fopen_s(&file, path, "wb") != 0 || !file)
		{
			return false;
		}

		std::fprintf(file, "P6\n%u %u\n255\n", width, height);
		const size_t written = std::fwrite(rgb.data(), 1, rgb.size(), file);
		std::fclose(file);
		return written == rgb.size();
	}

	// Sizes the destination with a size query, then copies one attribute.
	AssetSuite::Result CopyAttribute(
		AssetSuite::ContextHandle context,
		AssetSuite::MeshHandle mesh,
		uint32_t submesh,
		AssetSuite::MeshAttributeFlags attribute,
		std::vector<float>& values)
	{
		uint64_t requiredSize = 0;
		AssetSuite::Result result = AssetSuite::CopyMeshVertices(context, mesh, submesh, attribute, nullptr, 0, &requiredSize);
		if (result != AssetSuite::Result::ErrorOutputBufferTooSmall)
		{
			return result;
		}

		values.resize(static_cast<size_t>(requiredSize / sizeof(float)));
		return AssetSuite::CopyMeshVertices(context, mesh, submesh, attribute, values.data(), requiredSize, nullptr);
	}

	void PrintVertices(const char* label, const std::vector<float>& values, size_t components)
	{
		std::printf("  %s (%zu vertices):\n", label, values.size() / components);
		for (size_t vertex = 0; vertex * components < values.size(); ++vertex)
		{
			std::printf("    ");
			for (size_t component = 0; component < components; ++component)
			{
				std::printf("%8.3f", values[vertex * components + component]);
			}
			std::printf("\n");
		}
	}

	bool RunImageDemo(AssetSuite::ContextHandle context, const char* path)
	{
		std::printf("\nImage: %s\n", path);

		AssetSuite::ImageHandle image = nullptr;
		if (!Check(AssetSuite::DecodeImageFromFile(context, path, &image), "DecodeImageFromFile"))
		{
			return false;
		}

		bool ok = false;
		AssetSuite::ImageDesc desc = {};
		uint64_t requiredSize = 0;
		std::vector<uint8_t> pixels;
		if (Check(AssetSuite::GetImageDesc(context, image, &desc), "GetImageDesc"))
		{
			std::printf("  %u x %u, decoded as %s\n", desc.width, desc.height,
				desc.format == AssetSuite::PixelFormat::RGBA8 ? "RGBA8" : "RGB8");

			// A null destination with size zero asks how many bytes the copy needs.
			AssetSuite::Result result = AssetSuite::CopyImagePixels(
				context, image, AssetSuite::PixelFormat::RGB8, nullptr, 0, &requiredSize);
			if (result == AssetSuite::Result::ErrorOutputBufferTooSmall)
			{
				pixels.resize(static_cast<size_t>(requiredSize));
				result = AssetSuite::CopyImagePixels(
					context, image, AssetSuite::PixelFormat::RGB8, pixels.data(), pixels.size(), nullptr);
			}

			if (Check(result, "CopyImagePixels"))
			{
				std::printf("  copied %llu bytes of RGB8 pixels\n", static_cast<unsigned long long>(requiredSize));
				ok = WritePpm(OUTPUT_IMAGE, pixels, desc.width, desc.height);
				std::printf(ok ? "  wrote %s\n" : "  could not write %s\n", OUTPUT_IMAGE);
			}
		}

		Check(AssetSuite::ReleaseImage(context, &image), "ReleaseImage");
		return ok;
	}

	bool RunMeshDemo(AssetSuite::ContextHandle context, const char* path, const char* submeshName)
	{
		std::printf("\nMesh: %s\n", path);

		AssetSuite::MeshHandle mesh = nullptr;
		if (!Check(AssetSuite::DecodeMeshFromFile(context, path, &mesh), "DecodeMeshFromFile"))
		{
			return false;
		}

		bool ok = false;
		AssetSuite::MeshDesc desc = {};
		uint32_t submesh = 0;
		if (Check(AssetSuite::GetMeshDesc(context, mesh, &desc), "GetMeshDesc") &&
			Check(AssetSuite::FindMeshSubmesh(context, mesh, submeshName, &submesh), "FindMeshSubmesh"))
		{
			std::printf("  %u vertices, %u submeshes; \"%s\" is submesh %u\n",
				desc.vertexCount, desc.submeshCount, submeshName, submesh);

			ok = true;
			std::vector<float> values;
			if (Check(CopyAttribute(context, mesh, submesh, AssetSuite::MeshAttributeFlags::Position, values), "Copy positions"))
			{
				PrintVertices("positions", values, 3);
			}
			else
			{
				ok = false;
			}

			if (desc.attributeFlags & static_cast<uint32_t>(AssetSuite::MeshAttributeFlags::Normal))
			{
				ok = Check(CopyAttribute(context, mesh, submesh, AssetSuite::MeshAttributeFlags::Normal, values), "Copy normals") && ok;
				PrintVertices("normals", values, 3);
			}

			if (desc.attributeFlags & static_cast<uint32_t>(AssetSuite::MeshAttributeFlags::TexCoord))
			{
				ok = Check(CopyAttribute(context, mesh, submesh, AssetSuite::MeshAttributeFlags::TexCoord, values), "Copy texcoords") && ok;
				PrintVertices("texcoords", values, 2);
			}
		}

		Check(AssetSuite::ReleaseMesh(context, &mesh), "ReleaseMesh");
		return ok;
	}
}

int main(int argc, char** argv)
{
	const char* executablePath = argc > 0 ? argv[0] : nullptr;
	const std::string imagePath = argc > 1 ? argv[1] : DefaultAssetPath(executablePath, DEFAULT_IMAGE);
	const std::string meshPath = argc > 2 ? argv[2] : DefaultAssetPath(executablePath, DEFAULT_MESH);
	const char* submeshName = argc > 3 ? argv[3] : DEFAULT_SUBMESH;

	AssetSuite::Version version = {};
	if (!Check(AssetSuite::GetVersion(&version), "GetVersion"))
	{
		return 1;
	}
	std::printf("AssetSuite %u.%u.%u demo\n", version.major, version.minor, version.patch);

	AssetSuite::ContextHandle context = nullptr;
	if (!Check(AssetSuite::CreateContext(nullptr, &context), "CreateContext"))
	{
		return 1;
	}

	Check(AssetSuite::SetLoggingCallback(context, &OnLog, AssetSuite::LogLevel::Warning, nullptr), "SetLoggingCallback");

	const bool imageOk = RunImageDemo(context, imagePath.c_str());
	const bool meshOk = RunMeshDemo(context, meshPath.c_str(), submeshName);

	Check(AssetSuite::DestroyContext(&context), "DestroyContext");

	std::printf("\n%s\n", imageOk && meshOk ? "Done." : "Finished with errors.");
	return imageOk && meshOk ? 0 : 1;
}
