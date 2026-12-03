# Configure/build/run exactly the tests registered with CTest.
param(
    [string]$Generator = "MinGW Makefiles",
    [string]$BuildDir = "",
    [string]$Configuration = "Debug"
)
$ErrorActionPreference = "Stop"
$testSource = $PSScriptRoot
$repoRoot = Split-Path -Parent $testSource
if ([string]::IsNullOrWhiteSpace($BuildDir)) {
    $BuildDir = Join-Path $repoRoot "build/pc-tests"
}
cmake -S $testSource -B $BuildDir -G $Generator "-DCMAKE_BUILD_TYPE=$Configuration"
if ($LASTEXITCODE -ne 0) { throw "Test configure failed ($LASTEXITCODE)" }
cmake --build $BuildDir --config $Configuration --parallel 1
if ($LASTEXITCODE -ne 0) { throw "Test build failed ($LASTEXITCODE)" }
ctest --test-dir $BuildDir -C $Configuration --output-on-failure
if ($LASTEXITCODE -ne 0) { throw "CTest failed ($LASTEXITCODE)" }
exit 0
