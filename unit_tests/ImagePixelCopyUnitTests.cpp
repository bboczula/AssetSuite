#include <CppUnitTest.h>

#include <AssetSuite/AssetSuite.h>

#include <cstdint>
#include <string>
#include <vector>

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

// These tests use only the public 2.0 SDK surface and decode real image files
// from test_images. Both 3x2 images hold the same colors so the expected pixels
// are easy to read:
//   top row:    red, green, blue
//   bottom row: white, black, (10, 20, 30)
// pixel_copy_3x2_rgba.png also carries alpha 255, 128, 0 / 255, 255, 40.
namespace ImagePixelCopyTests
{
	constexpr const char* RgbBmpPath = "pixel_copy_3x2_rgb.bmp";
	constexpr const char* RgbaPngPath = "pixel_copy_3x2_rgba.png";

	const std::vector<uint8_t> ExpectedRgb8 = {
		255, 0, 0,     0, 255, 0,   0, 0, 255,
		255, 255, 255, 0, 0, 0,     10, 20, 30
	};

	const std::vector<uint8_t> ExpectedBmpRgba8 = {
		255, 0, 0, 255,     0, 255, 0, 255,   0, 0, 255, 255,
		255, 255, 255, 255, 0, 0, 0, 255,     10, 20, 30, 255
	};

	const std::vector<uint8_t> ExpectedPngRgba8 = {
		255, 0, 0, 255,     0, 255, 0, 128,   0, 0, 255, 0,
		255, 255, 255, 255, 0, 0, 0, 255,     10, 20, 30, 40
	};

	TEST_CLASS(CopyImagePixelsTests)
	{
	public:
		TEST_METHOD(BmpDecodesToRgb8PixelsTopRowFirst)
		{
			ContextScope scope;
			AssetSuite::ImageHandle image = DecodeFile(scope.context, RgbBmpPath);

			AssertImageDesc(scope.context, image, AssetSuite::PixelFormat::RGB8);
			AssertCopiedPixels(scope.context, image, AssetSuite::PixelFormat::RGB8, ExpectedRgb8);

			ReleaseImageForCleanup(scope.context, image);
		}

		TEST_METHOD(BmpExpandsToRgba8WithOpaqueAlpha)
		{
			ContextScope scope;
			AssetSuite::ImageHandle image = DecodeFile(scope.context, RgbBmpPath);

			AssertCopiedPixels(scope.context, image, AssetSuite::PixelFormat::RGBA8, ExpectedBmpRgba8);

			ReleaseImageForCleanup(scope.context, image);
		}

		TEST_METHOD(PngDecodesToRgba8PixelsFromBlob)
		{
			ContextScope scope;
			AssetSuite::BlobHandle blob = nullptr;
			AssetSuite::ImageHandle image = nullptr;
			Assert::IsTrue(AssetSuite::Result::Success == AssetSuite::LoadFile(scope.context, RgbaPngPath, &blob));
			Assert::IsTrue(AssetSuite::Result::Success == AssetSuite::DecodeImage(scope.context, blob, &image));
			Assert::IsTrue(AssetSuite::Result::Success == AssetSuite::ReleaseBlob(scope.context, &blob));

			AssertImageDesc(scope.context, image, AssetSuite::PixelFormat::RGBA8);
			AssertCopiedPixels(scope.context, image, AssetSuite::PixelFormat::RGBA8, ExpectedPngRgba8);

			ReleaseImageForCleanup(scope.context, image);
		}

		TEST_METHOD(PngDropsAlphaForRgb8)
		{
			ContextScope scope;
			AssetSuite::ImageHandle image = DecodeFile(scope.context, RgbaPngPath);

			AssertCopiedPixels(scope.context, image, AssetSuite::PixelFormat::RGB8, ExpectedRgb8);

			ReleaseImageForCleanup(scope.context, image);
		}

		TEST_METHOD(SmallBufferReportsRequiredSizeAndWritesNothing)
		{
			ContextScope scope;
			AssetSuite::ImageHandle image = DecodeFile(scope.context, RgbBmpPath);
			const uint64_t requiredSize = ExpectedBmpRgba8.size();

			uint64_t byteCount = 1234;
			Assert::IsTrue(AssetSuite::Result::ErrorOutputBufferTooSmall == AssetSuite::CopyImagePixels(
				scope.context, image, AssetSuite::PixelFormat::RGBA8, nullptr, 0, &byteCount));
			Assert::AreEqual(requiredSize, byteCount);

			std::vector<uint8_t> buffer(static_cast<size_t>(requiredSize - 1), 0xCD);
			byteCount = 1234;
			Assert::IsTrue(AssetSuite::Result::ErrorOutputBufferTooSmall == AssetSuite::CopyImagePixels(
				scope.context, image, AssetSuite::PixelFormat::RGBA8, buffer.data(), buffer.size(), &byteCount));
			Assert::AreEqual(requiredSize, byteCount);
			for (const uint8_t value : buffer)
			{
				Assert::AreEqual(static_cast<uint8_t>(0xCD), value);
			}

			Assert::IsTrue(AssetSuite::Result::ErrorOutputBufferTooSmall == AssetSuite::CopyImagePixels(
				scope.context, image, AssetSuite::PixelFormat::RGBA8, buffer.data(), buffer.size(), nullptr));

			ReleaseImageForCleanup(scope.context, image);
		}

		TEST_METHOD(LargerBufferWritesOnlyRequiredBytes)
		{
			ContextScope scope;
			AssetSuite::ImageHandle image = DecodeFile(scope.context, RgbBmpPath);

			std::vector<uint8_t> buffer(ExpectedRgb8.size() + 4, 0xCD);
			uint64_t byteCount = 0;
			Assert::IsTrue(AssetSuite::Result::Success == AssetSuite::CopyImagePixels(
				scope.context, image, AssetSuite::PixelFormat::RGB8, buffer.data(), buffer.size(), &byteCount));
			Assert::AreEqual(static_cast<uint64_t>(ExpectedRgb8.size()), byteCount);
			Assert::IsTrue(std::vector<uint8_t>(buffer.begin(), buffer.begin() + ExpectedRgb8.size()) == ExpectedRgb8);
			for (size_t i = ExpectedRgb8.size(); i < buffer.size(); ++i)
			{
				Assert::AreEqual(static_cast<uint8_t>(0xCD), buffer[i]);
			}

			ReleaseImageForCleanup(scope.context, image);
		}

		TEST_METHOD(InvalidArgumentsAreRejected)
		{
			ContextScope scope;
			ContextScope otherScope;
			AssetSuite::ImageHandle image = DecodeFile(scope.context, RgbBmpPath);
			std::vector<uint8_t> buffer(ExpectedBmpRgba8.size(), 0);
			uint64_t byteCount = 1234;

			Assert::IsTrue(AssetSuite::Result::ErrorInvalidContext == AssetSuite::CopyImagePixels(
				nullptr, image, AssetSuite::PixelFormat::RGBA8, buffer.data(), buffer.size(), &byteCount));
			Assert::AreEqual(static_cast<uint64_t>(0), byteCount);

			Assert::IsTrue(AssetSuite::Result::ErrorInvalidHandle == AssetSuite::CopyImagePixels(
				scope.context, nullptr, AssetSuite::PixelFormat::RGBA8, buffer.data(), buffer.size(), &byteCount));
			Assert::IsTrue(AssetSuite::Result::ErrorInvalidHandle == AssetSuite::CopyImagePixels(
				otherScope.context, image, AssetSuite::PixelFormat::RGBA8, buffer.data(), buffer.size(), &byteCount));

			byteCount = 1234;
			Assert::IsTrue(AssetSuite::Result::ErrorInvalidArgument == AssetSuite::CopyImagePixels(
				scope.context, image, AssetSuite::PixelFormat::Unknown, buffer.data(), buffer.size(), &byteCount));
			Assert::AreEqual(static_cast<uint64_t>(0), byteCount);
			Assert::IsTrue(AssetSuite::Result::ErrorInvalidArgument == AssetSuite::CopyImagePixels(
				scope.context, image, static_cast<AssetSuite::PixelFormat>(99), buffer.data(), buffer.size(), &byteCount));
			Assert::IsTrue(AssetSuite::Result::ErrorInvalidArgument == AssetSuite::CopyImagePixels(
				scope.context, image, AssetSuite::PixelFormat::RGBA8, nullptr, buffer.size(), &byteCount));

			// ReleaseImageForCleanup leaves the caller's copy of the handle stale.
			ReleaseImageForCleanup(scope.context, image);
			Assert::IsTrue(AssetSuite::Result::ErrorInvalidHandle == AssetSuite::CopyImagePixels(
				scope.context, image, AssetSuite::PixelFormat::RGBA8, buffer.data(), buffer.size(), &byteCount));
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

		static AssetSuite::ImageHandle DecodeFile(AssetSuite::ContextHandle context, const char* path)
		{
			AssetSuite::ImageHandle image = nullptr;
			Assert::IsTrue(AssetSuite::Result::Success == AssetSuite::DecodeImageFromFile(context, path, &image));
			Assert::IsNotNull(image);
			return image;
		}

		static void AssertImageDesc(AssetSuite::ContextHandle context, AssetSuite::ImageHandle image, AssetSuite::PixelFormat format)
		{
			AssetSuite::ImageDesc desc = {};
			Assert::IsTrue(AssetSuite::Result::Success == AssetSuite::GetImageDesc(context, image, &desc));
			Assert::AreEqual(3u, desc.width);
			Assert::AreEqual(2u, desc.height);
			Assert::IsTrue(format == desc.format);
		}

		static void AssertCopiedPixels(
			AssetSuite::ContextHandle context,
			AssetSuite::ImageHandle image,
			AssetSuite::PixelFormat format,
			const std::vector<uint8_t>& expected)
		{
			std::vector<uint8_t> pixels(expected.size(), 0xCD);
			uint64_t byteCount = 0;
			Assert::IsTrue(AssetSuite::Result::Success == AssetSuite::CopyImagePixels(
				context, image, format, pixels.data(), pixels.size(), &byteCount));
			Assert::AreEqual(static_cast<uint64_t>(expected.size()), byteCount);
			for (size_t i = 0; i < expected.size(); ++i)
			{
				Assert::AreEqual(expected[i], pixels[i], (L"pixel byte " + std::to_wstring(i)).c_str());
			}
		}

		static void ReleaseImageForCleanup(AssetSuite::ContextHandle context, AssetSuite::ImageHandle image)
		{
			Assert::IsTrue(AssetSuite::Result::Success == AssetSuite::ReleaseImage(context, &image));
			Assert::IsNull(image);
		}
	};
}
