# Assembles the binary SDK from a finished Debug and Release build and zips it.
#
#   scripts/build_and_test.ps1
#   scripts/package_sdk.ps1
#
# Produces dist/AssetSuite-<version>-win64/ and dist/AssetSuite-<version>-win64.zip.
param(
	[string]$OutputRoot = "dist"
)

$ErrorActionPreference = "Stop"
$repositoryRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
Push-Location $repositoryRoot
try {
	$versionHeader = Get-Content -Raw "include/AssetSuite/AssetSuiteVersion.h"
	$parts = foreach ($name in "MAJOR", "MINOR", "PATCH") {
		if ($versionHeader -notmatch "#define ASSETSUITE_VERSION_$name (\d+)") {
			throw "ASSETSUITE_VERSION_$name was not found in AssetSuiteVersion.h"
		}
		$Matches[1]
	}
	$version = $parts -join "."
	$packageName = "AssetSuite-$version-win64"
	$packageRoot = Join-Path $OutputRoot $packageName
	$zipPath = Join-Path $OutputRoot "$packageName.zip"

	$required = @(
		"bin/Release/bin/assetsuite_r.dll",
		"bin/Release/bin/assetsuite_r.pdb",
		"bin/Release/lib/assetsuite_r.lib",
		"bin/Debug/bin/assetsuite_d.dll",
		"bin/Debug/bin/assetsuite_d.pdb",
		"bin/Debug/lib/assetsuite_d.lib",
		"bin/Release/inc/AssetSuite/AssetSuite.h"
	)
	foreach ($file in $required) {
		if (-not (Test-Path -LiteralPath $file)) {
			throw "$file is missing. Build Debug and Release first (scripts/build_and_test.ps1)."
		}
	}

	$dllVersion = (Get-Item "bin/Release/bin/assetsuite_r.dll").VersionInfo.ProductVersion
	if ($dllVersion -ne $version) {
		throw "assetsuite_r.dll reports version $dllVersion but the headers say $version. Rebuild."
	}

	if (Test-Path -LiteralPath $packageRoot) { Remove-Item -LiteralPath $packageRoot -Recurse -Force }
	if (Test-Path -LiteralPath $zipPath) { Remove-Item -LiteralPath $zipPath -Force }

	$folders = "include/AssetSuite", "bin", "lib/cmake/AssetSuite", "examples/sdk_demo", "docs"
	foreach ($folder in $folders) {
		New-Item -ItemType Directory -Force -Path (Join-Path $packageRoot $folder) | Out-Null
	}

	# Headers come from the installed include tree that the validation checks.
	Copy-Item "bin/Release/inc/AssetSuite/*.h" (Join-Path $packageRoot "include/AssetSuite")

	Copy-Item "bin/Release/bin/assetsuite_r.dll", "bin/Release/bin/assetsuite_r.pdb" (Join-Path $packageRoot "bin")
	Copy-Item "bin/Debug/bin/assetsuite_d.dll", "bin/Debug/bin/assetsuite_d.pdb" (Join-Path $packageRoot "bin")
	Copy-Item "bin/Release/lib/assetsuite_r.lib", "bin/Debug/lib/assetsuite_d.lib" (Join-Path $packageRoot "lib")

	$cmakeRoot = Join-Path $packageRoot "lib/cmake/AssetSuite"
	Copy-Item "cmake/AssetSuiteConfig.cmake" $cmakeRoot
	$versionFile = (Get-Content -Raw "cmake/AssetSuiteConfigVersion.cmake.in").
		Replace("@VERSION@", $version).
		Replace("@VERSION_MAJOR@", $parts[0])
	[System.IO.File]::WriteAllText((Join-Path (Resolve-Path $cmakeRoot) "AssetSuiteConfigVersion.cmake"), $versionFile)

	$exampleRoot = Join-Path $packageRoot "examples/sdk_demo"
	Copy-Item "source/sdk_demo/main.cpp", "source/sdk_demo/CMakeLists.txt" $exampleRoot
	Copy-Item "test_images/girl_with_pearl_earring.bmp", "test_images/test_mesh.obj" $exampleRoot

	Copy-Item "docs/SDK.md" (Join-Path $packageRoot "README.md")
	Copy-Item "README.md" (Join-Path $packageRoot "docs/AssetSuite.md")
	Copy-Item "CHANGELOG.md", "LICENSE" $packageRoot

	Compress-Archive -Path $packageRoot -DestinationPath $zipPath -CompressionLevel Optimal

	Write-Host "SDK $version packaged:"
	Get-ChildItem -LiteralPath $packageRoot -Recurse -File |
		ForEach-Object { "  " + $_.FullName.Substring((Resolve-Path $packageRoot).Path.Length + 1) }
	Write-Host "Archive: $zipPath ($([math]::Round((Get-Item $zipPath).Length / 1MB, 2)) MB)"
}
finally {
	Pop-Location
}
