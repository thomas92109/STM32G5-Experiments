# Regenerate the CubeMX2 project and re-apply the approved post-generation patches.
#
# Usage (PowerShell 7, from anywhere):  pwsh tools/regenerate.ps1
# Steps: pre-check -> generate debug+release CMake/GCC -> save -> apply patches -> git status.
# Stops at the first failure. Review `git status` / `git diff` afterwards and commit the
# .ioc2 together with the regenerated output (AGENTS.md section 8).
$ErrorActionPreference = 'Stop'

$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$ioc2 = (Join-Path $root 'nucleo_g564re.ioc2') -replace '\\', '/'
$dest = $root -replace '\\', '/'

function Invoke-Step([string]$Name, [scriptblock]$Command) {
    Write-Host "== $Name"
    & $Command
    if ($LASTEXITCODE -ne 0) {
        Write-Error "$Name failed (exit $LASTEXITCODE)"
        exit $LASTEXITCODE
    }
}

Invoke-Step 'check-generate' { cube cube-agentic-ai-mx2-skill --check-generate -p $ioc2 }
Invoke-Step 'generate' {
    cube --with 1.2.0 mx ide-project generate -p $ioc2 --format CMake --destination $dest --force `
        --diff overwrite_with_backup --source include-packs-from-local `
        --build-target '.debug_GCC+NUCLEO-G564RE' '.release_GCC+NUCLEO-G564RE'
}
Invoke-Step 'save' { cube --with 1.2.0 mx project save -p $ioc2 }
Invoke-Step 'apply generated patches' { python -I (Join-Path $root 'tools/apply_generated_patches.py') }

Write-Host '== git status'
git -C $root status --short
