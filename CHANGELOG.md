# Changelog

## 2.0.0

AssetSuite 2.0 replaces the 1.x `AssetSuite::Manager` class with a context
based API. The 1.x API is gone: `Manager`, `ImageDecoders`, `MeshDecoders`,
`OutputFormat`, `ErrorCode` and the debug dump helpers are no longer in the
headers or exported from the DLL.

### Added

- `CreateContext` / `DestroyContext` and opaque handles for contexts, blobs,
  images and meshes.
- `LoadFile`, `DecodeImage`, `DecodeImageFromFile`, `DecodeMesh` and
  `DecodeMeshFromFile`, with format detection from file contents.
- `GetImageDesc` and `CopyImagePixels` to copy pixels into your own buffer as
  `RGB8` or `RGBA8`.
- `GetMeshDesc`, `FindMeshSubmesh`, `GetMeshSubmeshName` and
  `CopyMeshVertices` to list submeshes and copy positions, normals, texture
  coordinates and tangents into your own buffers.
- `SetLoggingCallback` to route warnings and errors to your own log.
- `GetVersion`, `GetResultString` and the `Result` error codes.
- `AssetSuiteVersion.h` with `ASSETSUITE_VERSION_*` macros, and version
  information in the DLL's file properties.
- A binary SDK package (headers, Debug and Release DLLs with symbols, import
  libraries, CMake package files and an example) attached to each GitHub
  release.

### Porting from 1.x

| 1.x `Manager` | 2.0 |
| --- | --- |
| `Manager manager;` | `CreateContext(nullptr, &context)` ... `DestroyContext(&context)` |
| `ImageLoadAndDecode(path)` | `DecodeImageFromFile(context, path, &image)` |
| `ImageLoad` + `ImageDecode` | `LoadFile` + `DecodeImage` |
| `ImageGet(OutputFormat::RGB8, pixels, desc)` | `GetImageDesc` + `CopyImagePixels(..., PixelFormat::RGB8, ...)` |
| `MeshLoadAndDecode(path, MeshDecoders::WAVEFRONT)` | `DecodeMeshFromFile(context, path, &mesh)` |
| `MeshGet("Name\r", MeshOutputFormat::POSITION, floats, desc)` | `FindMeshSubmesh(context, mesh, "Name", &index)` + `CopyMeshVertices(..., MeshAttributeFlags::Position, ...)` |
| `ErrorCode` | `Result`, with `GetResultString` |
| `StoreImageToFile` | no equivalent; the demo shows how to write a PPM yourself |

Group names are matched without the trailing `\r` that `MeshGet` needed.
Positions, normals and tangents are copied as three floats per vertex, where
`MeshGet` wrote four (`w` was `1` for positions and `0` for normals and
tangents); add the fourth component yourself if your vertex layout expects it.

## 1.0.0

First release, with the `Manager` API.
