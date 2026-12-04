[CmdletBinding()]
param(
    [Parameter(Mandatory, Position=0)]
    [ValidateSet('Build', 'Publish', 'PublishAndPlay', 'Play', 'Skirmish')]
    [string]$Action
)

$ErrorActionPreference = 'Stop'
$config = @{
    buildDir = 'build-win-gcc16'
    runDir = "$HOME/Games/ZeroHourReforged"
    profileDir = "$env:LOCALAPPDATA/ZeroHourReforged/ide-profile"
}
$localFile = Join-Path $PSScriptRoot 'windows-game.local.json'
if (Test-Path -LiteralPath $localFile) {
    $local = Get-Content -LiteralPath $localFile -Raw | ConvertFrom-Json
    foreach ($property in $local.PSObject.Properties) {
        if (!$config.ContainsKey($property.Name)) { throw "Unknown setting '$($property.Name)' in $localFile" }
        $config[$property.Name] = $property.Value
    }
}
foreach ($key in @($config.Keys)) {
    $path = $config[$key]
    if ([string]::IsNullOrWhiteSpace($path)) { throw "Missing $key in $localFile" }
    if (![IO.Path]::IsPathRooted($path)) { $path = Join-Path $PSScriptRoot $path }
    $config[$key] = [IO.Path]::GetFullPath($path).TrimEnd('\')
}

function Assert-PrivateDirectory([string]$path) {
    if ($path -match '\\steamapps\\common(?:\\|$)') { throw "Choose a staging directory outside Steam: $path" }
    for ($dir = [IO.DirectoryInfo]$path; $null -ne $dir; $dir = $dir.Parent) {
        if ($dir.Exists -and ($dir.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw "Choose a direct path for staging instead of the directory link '$dir'."
        }
    }
}

$runDir = $config.runDir
$exe = Join-Path $runDir 'generals.exe'
if ($Action -ne 'Build') {
    Assert-PrivateDirectory $runDir
    Assert-PrivateDirectory $config.profileDir

}

if ($Action -in 'Build','Publish','PublishAndPlay') {
    $buildDir = $config.buildDir
    $cacheFile = Join-Path $buildDir 'CMakeCache.txt'
    if (!(Test-Path -LiteralPath $cacheFile)) {
        throw "Configure the Windows GCC Release build described in PORTING.md or set buildDir in $localFile."
    }
    $cache = @{}
    foreach ($line in Get-Content -LiteralPath $cacheFile) {
        if ($line -match '^(CMAKE_\w+):[^=]+=(.*)$') { $cache[$matches[1]] = $matches[2] }
    }
    $codeDir = Join-Path $PSScriptRoot 'GeneralsMD\Code'
    if ([IO.Path]::GetFullPath($cache.CMAKE_HOME_DIRECTORY) -ne $codeDir -or
        $cache.CMAKE_BUILD_TYPE -ne 'Release' -or $cache.CMAKE_GENERATOR -ne 'Ninja' -or
        (Split-Path -Leaf $cache.CMAKE_CXX_COMPILER) -ne 'g++.exe') {
        throw "buildDir must point to this checkout's MinGW GCC Release Ninja build."
    }
    $compilerBin = Split-Path -Parent $cache.CMAKE_CXX_COMPILER
    $env:PATH = "$compilerBin;$env:PATH"
    & $cache.CMAKE_COMMAND --build $buildDir --target generals --parallel 1
    if ($LASTEXITCODE) { throw "Building generals failed ($LASTEXITCODE)." }
    if ($Action -eq 'Build') { return }

    if ($runDir -in $buildDir,([IO.Path]::GetFullPath((Join-Path $codeDir '..\Run')))) {
        throw 'Choose a separate staged runDir to preserve the full build executable.'
    }
    [IO.Directory]::CreateDirectory($runDir) | Out-Null
    $active = Get-Process -Name generals -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $exe }
    if ($active) { throw "Close the game running from $runDir before publishing." }
    $tempExe = Join-Path $runDir ("generals-{0}.tmp" -f [guid]::NewGuid())
    try {
        & $cache.CMAKE_STRIP --strip-all -o $tempExe (Join-Path $buildDir 'generals.exe')
        if ($LASTEXITCODE) { throw "Stripping generals.exe failed ($LASTEXITCODE)." }

        # A pre-existing build tree can acquire this cache entry during the build above.
        $python = (Select-String -LiteralPath $cacheFile -Pattern '^ZH_OVERLAY_PYTHON:INTERNAL=(.+)$').Matches.Groups[1].Value
        if (!$python) { throw "CMake did not configure the overlay interpreter in $cacheFile." }
        & $python (Join-Path $codeDir 'Tools/stage_overlay.py') (Join-Path $codeDir 'Data') $runDir --update-package
        if ($LASTEXITCODE) { throw "Staging the release overlay failed ($LASTEXITCODE)." }
        $nativeShaders = Join-Path $codeDir 'Data/dx11shaders.shipped'
        if (Test-Path -LiteralPath $nativeShaders) { Copy-Item -LiteralPath $nativeShaders -Destination $runDir -Force }
        $builtRuntime = Join-Path $codeDir '..\Run'
        foreach ($name in 'avcodec-62.dll','avformat-62.dll','avutil-60.dll','swresample-6.dll','swscale-9.dll') {
            & robocopy.exe $builtRuntime $runDir $name /R:1 /W:1 /NFL /NDL /NJH /NJS /NP | Out-Null
            if ($LASTEXITCODE -ge 8 -or !(Test-Path -LiteralPath (Join-Path $runDir $name))) {
                throw "Could not stage $name from the Windows build."
            }
        }
        foreach ($name in 'libgcc_s_seh-1.dll','libmcfgthread-2.dll') {
            Copy-Item -LiteralPath (Join-Path $compilerBin $name) -Destination $runDir -Force
        }
        if ([IO.File]::Exists($exe)) {
            # File.Replace needs a true null for its optional backup path on Windows PowerShell.
            [IO.File]::Replace($tempExe, $exe, [System.Management.Automation.Language.NullString]::Value)
        } else {
            [IO.File]::Move($tempExe, $exe)
        }
        Write-Host "Published $exe ($((Get-Item -LiteralPath $exe).Length) bytes)."
    } finally {
        if ([IO.File]::Exists($tempExe)) { [IO.File]::Delete($tempExe) }
    }
    if ($Action -eq 'Publish') { return }
}

if (!(Test-Path -LiteralPath $exe -PathType Leaf)) { throw "Publish the thin executable to $runDir first." }
$env:ZH_USER_DATA_DIR = $config.profileDir
[IO.Directory]::CreateDirectory($config.profileDir) | Out-Null
$gameArgs = @('-nosizzle','-multiInstance')
if ($Action -eq 'Skirmish') {
    $gameArgs += '-quickstart','-randommap','0','2','-autoskirmish','2','-aidiff','brutal',
                 '-seed','0','-observer','-autocamera','10','-showHudOverlay','-maxframes','12000'
}
Write-Host "Starting $exe with profile $env:ZH_USER_DATA_DIR"
$game = Start-Process -FilePath $exe -WorkingDirectory $runDir -ArgumentList $gameArgs -PassThru -Wait
exit $game.ExitCode
