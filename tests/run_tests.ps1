# PC 端单元测试一键构建+运行脚本（PowerShell）。
# 用法：在仓库根目录执行  pwsh -File tests/run_tests.ps1
# 说明：使用主机 GCC（MinGW Makefiles），构建产物输出到仓库外的 build-tests 目录。
$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $MyInvocation.MyCommand.Path   # tests 目录
$src  = Split-Path -Parent $repo                          # 仓库根目录
$build = Join-Path $src "build-tests"

Write-Host "[1/3] 配置测试工程 ..."
cmake -S $repo -B $build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug
if ($LASTEXITCODE -ne 0) { throw "配置失败" }

Write-Host "[2/3] 构建测试 ..."
cmake --build $build -- -j1
if ($LASTEXITCODE -ne 0) { throw "构建失败" }

Write-Host "[3/3] 运行测试 ..."
$failed = $false
foreach ($t in "test_error_code","test_app_state","test_actuator") {
    $exe = Join-Path $build ($t + ".exe")
    Write-Host "----- $t -----"
    & $exe
    if ($LASTEXITCODE -ne 0) { $failed = $true }
}
if ($failed) { Write-Host "RESULT: FAIL"; exit 1 }
Write-Host "RESULT: ALL PASS"
exit 0
