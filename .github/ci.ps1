param(
    [Parameter(Mandatory = $true)]
    [ValidateSet('check-changes', 'vcpkg-baseline', 'bootstrap-vcpkg', 'test')]
    [string]$Step
)

$ErrorActionPreference = 'Stop'

switch ($Step) {
    'check-changes' {
        git rev-parse --verify --quiet "$env:BASE_SHA^{commit}" >$null
        $baseExists = $LASTEXITCODE -eq 0
        if ($baseExists) {
            git diff --quiet --no-renames $env:BASE_SHA $env:GITHUB_SHA -- . ':(exclude,top)research/**'
        }
        if ($baseExists -and $LASTEXITCODE -eq 0) {
            'build=false' >> $env:GITHUB_OUTPUT
        } else {
            'build=true' >> $env:GITHUB_OUTPUT
        }
        exit 0
    }
    'vcpkg-baseline' {
        $baseline = (Get-Content src/vcpkg.json -Raw | ConvertFrom-Json).'builtin-baseline'
        if ($baseline -cnotmatch '^[0-9a-f]{40}$') { throw 'Invalid vcpkg baseline' }
        "baseline=$baseline" >> $env:GITHUB_OUTPUT
    }
    'bootstrap-vcpkg' {
        if ($IsWindows) {
            ./vcpkg/bootstrap-vcpkg.bat -disableMetrics
        } else {
            ./vcpkg/bootstrap-vcpkg.sh -disableMetrics
        }
    }
    'test' {
        if ($IsWindows) {
            ./src/dev.ps1 test --ship
        } else {
            ./src/dev.sh test --ship
        }
    }
}
