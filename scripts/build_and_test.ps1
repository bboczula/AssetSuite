# Builds Debug and Release x64, runs the unit tests and the public header
# validation, the same steps CI runs. Pass -Premake to point at premake5.exe
# when it is not on PATH.
param(
	[string]$Premake = "premake5",
	[string[]]$Configurations = @("Debug", "Release")
)

$ErrorActionPreference = "Stop"
$repositoryRoot = Resolve-Path (Join-Path $PSScriptRoot "..")
Push-Location $repositoryRoot
try {
	$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
	$vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
	if (-not $vsPath) { throw "Visual Studio with C++ tools was not found." }
	$msbuild = Join-Path $vsPath "MSBuild\Current\Bin\MSBuild.exe"
	$vstest = Join-Path $vsPath "Common7\IDE\CommonExtensions\Microsoft\TestWindow\vstest.console.exe"

	& $Premake vs2022
	if ($LASTEXITCODE -ne 0) { throw "premake failed" }

	# MSBuild refuses to start when both PATH and Path are set.
	$pathValue = [Environment]::GetEnvironmentVariable("Path", "Process")
	if (-not $pathValue) { $pathValue = [Environment]::GetEnvironmentVariable("PATH", "Process") }
	[Environment]::SetEnvironmentVariable("PATH", $null, "Process")
	[Environment]::SetEnvironmentVariable("Path", $pathValue, "Process")

	foreach ($configuration in $Configurations) {
		& $msbuild build/AssetSuite.sln /m /nologo /v:minimal /p:Configuration=$configuration /p:Platform=x64
		if ($LASTEXITCODE -ne 0) { throw "$configuration build failed" }
		& $vstest "bin/$configuration/tests/UnitTest.dll"
		if ($LASTEXITCODE -ne 0) { throw "$configuration unit tests failed" }
		& "./bin/$configuration/validation/PublicHeaderCompile.exe"
		if ($LASTEXITCODE -ne 0) { throw "$configuration public header validation failed" }
	}
}
finally {
	Pop-Location
}
