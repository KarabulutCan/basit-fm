$ErrorActionPreference = 'Stop'
$locator = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$cmake = Get-Command cmake.exe -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Source -First 1
if (-not $cmake -and (Test-Path -LiteralPath $locator)) {
    $cmake = & $locator -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe' | Select-Object -First 1
}
if (-not $cmake) { throw 'CMake bulunamadı. Visual Studio C++ masaüstü ve CMake araçlarını kurun.' }

$build = Join-Path $PSScriptRoot 'build'
& $cmake -S $PSScriptRoot -B $build -A x64 -DFMENGINE_BUILD_GAME=ON -DBUILD_TESTING=ON
if ($LASTEXITCODE) { exit $LASTEXITCODE }
& $cmake --build $build --config Release --parallel
if ($LASTEXITCODE) { exit $LASTEXITCODE }
$ctest = Join-Path (Split-Path -Parent $cmake) 'ctest.exe'
& $ctest --test-dir $build -C Release --output-on-failure
if ($LASTEXITCODE) { exit $LASTEXITCODE }

$package = Join-Path (Split-Path -Parent $PSScriptRoot) 'Build/Basit FM'
& $cmake --install $build --config Release --component BasitFMGame --prefix $package
if ($LASTEXITCODE) { exit $LASTEXITCODE }
Write-Host ("Oyun derlemesi: {0}" -f (Join-Path $package 'Basit FM.exe'))
exit 0
