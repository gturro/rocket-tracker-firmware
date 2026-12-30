<#
.SYNOPSIS
Provisions a factory identity on an ESP32-C3 and then restores the normal firmware.

.EXAMPLE
.\tools\factory-provisioning\provision.ps1 -Port COM3

.EXAMPLE
.\tools\factory-provisioning\provision.ps1 -Port COM3 -Resume
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [ValidatePattern('^COM\d+$')]
    [string]$Port,

    [Parameter(Mandatory)]
    [ValidatePattern('^https://')]
    [string]$BackendUrl,

    [string]$CaFile,

    # Register the identity already on the device instead of creating one.
    [switch]$Resume,

    [string]$PioPath
)

$ErrorActionPreference = 'Stop'
# Exit codes are checked explicitly; $ErrorActionPreference does not cover native programs.
$PSNativeCommandUseErrorActionPreference = $false

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$venvDir = Join-Path $PSScriptRoot '.venv'
$venvPython = Join-Path $venvDir 'Scripts\python.exe'

function Invoke-Step {
    param([string]$Name, [scriptblock]$Command)

    Write-Host "`n==> $Name" -ForegroundColor Cyan
    & $Command
    if ($LASTEXITCODE -ne 0) {
        throw "$Name failed (exit code $LASTEXITCODE)."
    }
}

function Find-Pio {
    if ($PioPath) { return (Get-Command $PioPath).Source }
    $onPath = Get-Command pio -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($onPath) { return $onPath.Source }
    foreach ($coreDir in @($env:PLATFORMIO_CORE_DIR, (Join-Path $HOME '.platformio'))) {
        if (-not $coreDir) { continue }
        $candidate = Join-Path $coreDir 'penv\Scripts\pio.exe'
        if (Test-Path $candidate) { return $candidate }
    }
    throw 'PlatformIO was not found. Pass its location with -PioPath.'
}

function Test-Venv {
    if (-not (Test-Path $venvPython)) { return $false }
    $ErrorActionPreference = 'Continue'
    & $venvPython -c 'import _cffi_backend, serial; from cryptography.hazmat.primitives.asymmetric import ec' 2>$null
    return $LASTEXITCODE -eq 0
}

function Initialize-Venv {
    if (Test-Venv) { return }

    $python = Get-Command py, python -CommandType Application -All -ErrorAction SilentlyContinue |
        Where-Object { -not $_.Source.StartsWith($venvDir, [StringComparison]::OrdinalIgnoreCase) } |
        Where-Object {
            $ErrorActionPreference = 'Continue'
            & $_.Source -c 'import sys; sys.exit(0 if sys.version_info >= (3, 10) else 1)' 2>$null
            $LASTEXITCODE -eq 0
        } |
        Select-Object -First 1
    if (-not $python) { throw 'Python 3.10 or later was not found.' }

    if (Test-Path $venvDir) {
        Write-Host 'The Python environment is broken or incomplete; recreating it.' -ForegroundColor Yellow
        Remove-Item $venvDir -Recurse -Force
    }
    Invoke-Step 'Create Python environment' { & $python.Source -m venv $venvDir }
    Invoke-Step 'Install Python dependencies' {
        & $venvPython -m pip install --no-cache-dir -r (Join-Path $PSScriptRoot 'requirements.txt')
    }
    if (-not (Test-Venv)) { throw 'The Python dependencies still cannot be imported.' }
}

$stage = 'setup'
try {
    $pio = Find-Pio
    if ($CaFile) { $CaFile = (Resolve-Path $CaFile).Path }
    Initialize-Venv

    # Ask before flashing so a missing token cannot leave the device half-way.
    $token = $env:FACTORY_ADMIN_TOKEN
    if (-not $token) {
        $secure = Read-Host 'Admin bearer token (right-click to paste)' -AsSecureString
        $token = [System.Net.NetworkCredential]::new('', $secure).Password
    }
    $token = $token.Trim()
    if ($token -match '^\p{Cc}$') {
        throw 'Paste did not work: Ctrl+V typed a control character. Right-click to paste the token instead.'
    }
    if ($token -cnotmatch '^[!-~]+$') { throw 'The token is empty or contains spaces, control or non-ASCII characters.' }

    Invoke-Step 'Upload provisioning firmware' {
        & $pio run -d (Join-Path $PSScriptRoot 'firmware') -t upload --upload-port $Port
    }
    # Give the USB serial port time to reappear after the reset.
    Start-Sleep -Seconds 3

    $stage = 'registration'
    $arguments = @((Join-Path $PSScriptRoot 'provision.py'), '--port', $Port, '--backend-url', $BackendUrl)
    if ($CaFile) { $arguments += '--ca-file', $CaFile }
    if ($Resume) { $arguments += '--resume' }
    $previousToken = $env:FACTORY_ADMIN_TOKEN
    try {
        $env:FACTORY_ADMIN_TOKEN = $token
        Invoke-Step 'Provision and register the device' { & $venvPython @arguments }
    }
    finally {
        $env:FACTORY_ADMIN_TOKEN = $previousToken
    }

    $stage = 'firmware'
    Invoke-Step 'Upload normal firmware' {
        & $pio run -d $repoRoot -e esp32-c3 -t upload --upload-port $Port
    }
    Write-Host "`nProvisioning complete." -ForegroundColor Green
}
catch {
    Write-Host "`nSTOPPED: $($_.Exception.Message)" -ForegroundColor Red
    switch ($stage) {
        'setup' { Write-Host 'Fix the problem and run the script again.' }
        'registration' {
            Write-Host 'Normal firmware was NOT uploaded. Do not erase the device.'
            Write-Host 'If an identity was created (see the output above), check the backend, then rerun with -Resume.'
        }
        'firmware' {
            Write-Host 'The device is already registered; do not provision it again. Retry only the upload:'
            Write-Host "  & '$pio' run -d '$repoRoot' -e esp32-c3 -t upload --upload-port $Port"
        }
    }
    exit 1
}
