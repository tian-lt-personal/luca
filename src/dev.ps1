$ErrorActionPreference = 'Stop'

$usage = 'Usage: dev.ps1 {build|test} [--ship] | format'
if ($args.Count -lt 1 -or $args.Count -gt 2) {
    [Console]::Error.WriteLine($usage)
    exit 2
}
if ($args[0] -ceq '-h' -or $args[0] -ceq '--help') {
    if ($args.Count -ne 1) {
        [Console]::Error.WriteLine($usage)
        exit 2
    }
    Write-Output $usage
    exit 0
}
if (@('build', 'test', 'format') -cnotcontains $args[0] -or
    ($args.Count -eq 2 -and ($args[1] -cne '--ship' -or $args[0] -ceq 'format'))) {
    [Console]::Error.WriteLine($usage)
    exit 2
}

$action = $args[0]
$preset = if ($args.Count -eq 2) { 'ship' } else { 'dev' }
Push-Location $PSScriptRoot
try {
    if ($action -ceq 'format') {
        $formatter = (Get-Command clang-format.exe -CommandType Application).Source
        $directories = [System.Collections.Generic.Stack[string]]::new()
        $directories.Push($PSScriptRoot)
        while ($directories.Count -gt 0) {
            foreach ($item in Get-ChildItem -LiteralPath $directories.Pop() -Force) {
                if ($item.Attributes -band [System.IO.FileAttributes]::ReparsePoint) { continue }
                if ($item.PSIsContainer) {
                    if (@('b_', 'build', 'Testing', 'vcpkg_installed', '.git') -cnotcontains $item.Name) {
                        $directories.Push($item.FullName)
                    }
                } elseif ($item.Name -cmatch '\.(c|cc|cpp|cxx|h|hh|hpp|hxx|ipp|tpp|inl|ixx|cppm)$') {
                    & $formatter -i --style=file -- $item.FullName
                    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
                }
            }
        }
    } else {
        if ($action -ceq 'test') {
            & cmake --preset $preset -DBUILD_TESTING=ON
        } else {
            & cmake --preset $preset
        }
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
        & cmake --build --preset $preset --parallel
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
        if ($action -ceq 'test') {
            & ctest --preset $preset --no-tests=error
            if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
        }
    }
} finally {
    Pop-Location
}
