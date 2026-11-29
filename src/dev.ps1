<#
.SYNOPSIS
    Format, build, test, or install LUCA.
.EXAMPLE
    ./dev.ps1 test -Configuration Release
.EXAMPLE
    ./dev.ps1 install -Prefix /usr/local/luca-cpp
#>
param(
    [Parameter(Mandatory = $true, Position = 0)]
    [ValidateSet('format', 'build', 'test', 'install')]
    [string]$Command,
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration,
    [string]$Prefix,
    [switch]$InstallOnly
)

$ErrorActionPreference = 'Stop'
$windows = $env:OS -eq 'Windows_NT'
if (-not $Configuration) { $Configuration = if ($Command -eq 'install') { 'Release' } else { 'Debug' } }
if (-not $Prefix) { $Prefix = if ($windows) { Join-Path $env:ProgramFiles 'luca-cpp' } else { '/usr/local/luca-cpp' } }
$Prefix = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Prefix)
$preset = if ($windows) { 'vsdbg' } else { 'ci-gcc' }
$buildDir = Join-Path $PSScriptRoot "b_/$preset"

function Invoke-Checked {
    param([string]$Program, [string[]]$Arguments)
    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Program failed with exit code $LASTEXITCODE." }
}

function Build {
    if (-not $env:VCPKG_ROOT) { throw 'Set VCPKG_ROOT to your vcpkg checkout.' }
    if (-not (Get-Command re2c -ErrorAction SilentlyContinue)) { throw 're2c was not found on PATH.' }
    $configureArgs = @('--preset', $preset)
    if (-not $windows) { $configureArgs += "-DCMAKE_BUILD_TYPE=$Configuration" }
    if ($Command -eq 'test') { $configureArgs += '-DBUILD_TESTING=ON' }
    Invoke-Checked cmake $configureArgs
    $buildArgs = @('--build', '--preset', $preset, '--config', $Configuration)
    if ($Command -eq 'install') { $buildArgs += @('--target', 'lucacli') }
    Invoke-Checked cmake $buildArgs
}

function Format-Sources {
    $formatter = Get-Command clang-format -ErrorAction SilentlyContinue | Select-Object -First 1 -ExpandProperty Source
    if (-not $formatter -and $windows) {
        $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
        if (Test-Path $vswhere) {
            $vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
            if ($vs) {
                $formatter = @('x64', 'ARM64') | ForEach-Object { Join-Path $vs "VC/Tools/Llvm/$_/bin/clang-format.exe" } |
                    Where-Object { Test-Path $_ } | Select-Object -First 1
            }
        }
    }
    if (-not $formatter) { throw 'clang-format was not found on PATH or in Visual Studio.' }

    $extensions = @('.c', '.cc', '.cpp', '.cxx', '.h', '.hh', '.hpp', '.hxx')
    $generatedLexer = Join-Path $PSScriptRoot 'luca/lexer.cpp'
    $buildRoot = Join-Path $PSScriptRoot 'b_'
    $files = Get-ChildItem $PSScriptRoot -Recurse -File | Where-Object {
        -not $_.FullName.StartsWith($buildRoot + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase) -and
        $_.FullName -ine $generatedLexer -and $extensions -contains $_.Extension.ToLowerInvariant()
    } | Sort-Object FullName
    if (-not $files) { throw 'No C/C++ source files were found.' }
    Write-Host "Formatting $($files.Count) files with $formatter"
    foreach ($file in $files) { Invoke-Checked $formatter @('-i', '--style=file', '--', $file.FullName) }
}

function Install {
    $installArgs = @('--install', $buildDir, '--config', $Configuration, '--prefix', $Prefix)
    if ($windows) {
        $admin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole(
            [Security.Principal.WindowsBuiltInRole]::Administrator)
        if (-not $admin) {
            $shell = (Get-Process -Id $PID).Path
            $arguments = "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" install -Configuration $Configuration -Prefix `"$Prefix`" -InstallOnly"
            $process = Start-Process $shell -Verb RunAs -ArgumentList $arguments -Wait -PassThru
            if ($process.ExitCode -ne 0) { throw "Elevated install failed with exit code $($process.ExitCode)." }
        } else {
            Invoke-Checked cmake $installArgs
        }
    } else {
        $parent = $Prefix
        while (-not (Test-Path $parent)) { $parent = Split-Path $parent -Parent }
        & test -w $parent
        if ($LASTEXITCODE -eq 0) { Invoke-Checked cmake $installArgs }
        else { Invoke-Checked sudo (@('cmake') + $installArgs) }
    }
}

try {
    Push-Location $PSScriptRoot
    if ($InstallOnly) {
        Install
    } else {
        switch ($Command) {
            'format' { Format-Sources }
            'build' { Build }
            'test' {
                Build
                Invoke-Checked ctest @('--test-dir', $buildDir, '-C', $Configuration, '--output-on-failure')
            }
            'install' {
                Build
                Install
                $binDir = Join-Path $Prefix 'bin'
                $executable = Join-Path $binDir $(if ($windows) { 'luca.exe' } else { 'luca' })
                if (-not (Test-Path $executable)) { throw "Installed executable not found: $executable" }
                if ($windows) {
                    $userPath = [Environment]::GetEnvironmentVariable('Path', 'User')
                    if (-not (($userPath -split ';') | Where-Object { $_.TrimEnd('\') -ieq $binDir.TrimEnd('\') })) {
                        [Environment]::SetEnvironmentVariable('Path', (@($userPath, $binDir) | Where-Object { $_ }) -join ';', 'User')
                        Write-Host "Added $binDir to the user PATH. Open a new terminal to use it."
                    }
                } else {
                    $profileFile = Join-Path $HOME '.profile'
                    $quotedBin = $binDir.Replace("'", "'`"'`"'")
                    $pathLine = "export PATH='$quotedBin':`$PATH"
                    if (-not (Test-Path $profileFile) -or -not (Get-Content $profileFile | Where-Object { $_ -ceq $pathLine })) {
                        Add-Content -Path $profileFile -Value "`n$pathLine"
                        Write-Host "Added $binDir to $profileFile. Open a new login shell to use it."
                    }
                }
                Write-Host "Installed $executable"
            }
        }
    }
} catch {
    Write-Error $_ -ErrorAction Continue
    exit 1
} finally {
    Pop-Location
}
