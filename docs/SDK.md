# AssetSuite SDK

This is the prebuilt AssetSuite SDK for Windows x64, built with Visual Studio
2022. It holds everything you need to decode images and meshes from your own
program without building AssetSuite yourself. The full API guide is in
`docs/AssetSuite.md`, and every function is documented in its header.

## What is in the package

| Path | Contents |
| --- | --- |
| `include/AssetSuite/` | the public headers; include `<AssetSuite/AssetSuite.h>` |
| `bin/assetsuite_r.dll`, `bin/assetsuite_r.pdb` | Release DLL and its symbols |
| `bin/assetsuite_d.dll`, `bin/assetsuite_d.pdb` | Debug DLL and its symbols |
| `lib/assetsuite_r.lib`, `lib/assetsuite_d.lib` | import libraries for the two DLLs |
| `lib/cmake/AssetSuite/` | CMake package files for `find_package(AssetSuite)` |
| `examples/sdk_demo/` | a small console program with a CMake project and sample assets |
| `docs/AssetSuite.md` | the API guide |
| `CHANGELOG.md`, `LICENSE` | release notes and the MIT license |

Link the Release library in your release builds and the Debug library in your
debug builds, and ship the matching DLL next to your executable. The API only
passes plain structs, enums, opaque handles and caller-owned buffers across the
DLL boundary, so mixing them (a Debug program with the Release DLL) also works;
the Debug DLL is there for stepping into AssetSuite and for its extra checks.

## Using it from Visual Studio

1. Add `<sdk>\include` to **C/C++ > General > Additional Include Directories**.
2. Add `<sdk>\lib` to **Linker > General > Additional Library Directories**.
3. Add `assetsuite_d.lib` (Debug) or `assetsuite_r.lib` (Release) to
   **Linker > Input > Additional Dependencies**.
4. Copy `assetsuite_d.dll` or `assetsuite_r.dll` next to your executable, for
   example with a post-build event:
   `xcopy /y /d "<sdk>\bin\assetsuite_r.dll" "$(OutDir)"`.

## Using it from CMake

```cmake
find_package(AssetSuite 2.0 REQUIRED CONFIG)
target_link_libraries(MyApp PRIVATE AssetSuite::AssetSuite)

# Copy the DLL next to the executable.
add_custom_command(TARGET MyApp POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E copy_if_different
		$<TARGET_FILE:AssetSuite::AssetSuite> $<TARGET_FILE_DIR:MyApp>)
```

Configure with `-DCMAKE_PREFIX_PATH=<sdk>`. The Debug configuration links
`assetsuite_d`; Release, RelWithDebInfo and MinSizeRel link `assetsuite_r`.

## Checking the version

`<AssetSuite/AssetSuiteVersion.h>` (included by `AssetSuite.h`) defines
`ASSETSUITE_VERSION_MAJOR`, `ASSETSUITE_VERSION_MINOR`,
`ASSETSUITE_VERSION_PATCH`, `ASSETSUITE_VERSION_STRING` and
`ASSETSUITE_VERSION`. `AssetSuite::GetVersion` returns the version of the DLL
that is actually loaded, so you can check that it matches the headers:

```cpp
AssetSuite::Version version = {};
AssetSuite::GetVersion(&version);
if (version.major != ASSETSUITE_VERSION_MAJOR)
{
	// The DLL next to the executable is from another major release.
}
```

The DLLs also carry the version in their file properties.

## Running the example

```
cmake -S examples/sdk_demo -B build-demo
cmake --build build-demo --config Release
build-demo\Release\DemoApplication.exe
```

It decodes `girl_with_pearl_earring.bmp`, writes its pixels to `output.ppm`,
then decodes `test_mesh.obj` and prints the vertices of `TriangleOne_Mesh`.

## Source code

The source code, build scripts and tests are at
<https://github.com/bboczula/AssetSuite>.
