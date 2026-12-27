# Builds Overdrive and leaves the finished mod at dist\overdrive.menu.geode
# Usage:  powershell -ExecutionPolicy Bypass -File build.ps1 [-Install] [-Clean]
param([switch]$Install, [switch]$Clean)
$ErrorActionPreference = 'Stop'

$root  = $PSScriptRoot -replace '\\', '/'
$tools = "$root/.toolchain"
if (-not (Test-Path "$tools/llvm/bin/clang-cl.exe")) { throw "The .toolchain folder is missing, so there is no compiler to build with." }

$msvc = (Get-ChildItem "$tools/winsdk/VC/Tools/MSVC" | Select-Object -First 1).FullName -replace '\\', '/'
$kit  = "$tools/winsdk/Windows Kits/10"
$sdk  = (Get-ChildItem "$kit/Include" | Select-Object -First 1).Name

$env:GEODE_SDK = "$tools/geode"
$env:CPM_SOURCE_CACHE = "$tools/cpm"
$env:PATH = "$tools/llvm/bin;$tools/ninja;$env:PATH"
$env:INCLUDE = (@("$msvc/include") + (@('ucrt', 'um', 'shared', 'winrt', 'cppwinrt') | ForEach-Object { "$kit/Include/$sdk/$_" })) -join ';'
$env:LIB = @("$msvc/lib/x64", "$kit/Lib/$sdk/ucrt/x64", "$kit/Lib/$sdk/um/x64") -join ';'

$cmake = (Get-ChildItem "$tools/cmake" -Recurse -Filter cmake.exe | Select-Object -First 1).FullName
$cli   = (Get-ChildItem "$tools/geode-cli" -Recurse -Filter geode.exe | Select-Object -First 1).FullName -replace '\\', '/'
$build = "$root/build"
if ($Clean -and (Test-Path $build)) { Remove-Item $build -Recurse -Force }

if (-not (Test-Path "$build/build.ninja")) {
    & $cmake -S $root -B $build -G Ninja `
        -DCMAKE_BUILD_TYPE=Release `
        -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl `
        -DCMAKE_LINKER=lld-link -DCMAKE_RC_COMPILER=llvm-rc -DCMAKE_MT=llvm-mt `
        "-DGEODE_BINDINGS_REPO_PATH=$tools/bindings" "-DGEODE_CLI=$cli" -DGEODE_DONT_INSTALL_MODS=ON
    if ($LASTEXITCODE -ne 0) { throw "Configuring failed." }
}
& $cmake --build $build
if ($LASTEXITCODE -ne 0) { throw "Building failed." }

New-Item -ItemType Directory -Force "$root/dist" | Out-Null
Copy-Item "$build/overdrive.menu.geode" "$root/dist/overdrive.menu.geode" -Force
Write-Host "Built $root/dist/overdrive.menu.geode"

if ($Install) {
    $steam = (Get-ItemProperty 'HKCU:\Software\Valve\Steam').SteamPath
    $libraries = Get-Content "$steam/steamapps/libraryfolders.vdf" | Select-String '"path"\s+"(.+)"' | ForEach-Object { $_.Matches[0].Groups[1].Value -replace '\\\\', '\' }
    $mods = $libraries | ForEach-Object { "$_\steamapps\common\Geometry Dash\geode\mods" } | Where-Object { Test-Path $_ } | Select-Object -First 1
    if (-not $mods) { throw "Couldn't find a Geometry Dash install with Geode." }
    Copy-Item "$root/dist/overdrive.menu.geode" $mods -Force
    Write-Host "Installed to $mods. Restart Geometry Dash to load it."
}
