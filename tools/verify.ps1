# GPUI-C Windows Local Verification Runner
# Usage:
#   pwsh -File ./tools/verify.ps1 -Target windows -Arch x64
#   pwsh -File ./tools/verify.ps1 -Target windows -Arch arm64
#   pwsh -File ./tools/verify.ps1 -Target android-emulator
# Exit codes: 0 = pass, 1 = failed, 2 = incomplete/blocked
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidateSet("windows", "android-emulator")]
    [string]$Target,

    [ValidateSet("x64", "arm64")]
    [string]$Arch = "x64",

    [ValidateSet("ON", "OFF")]
    [string]$Gsap = "ON"
)

$ErrorActionPreference = "Stop"
$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$HostArch = $env:PROCESSOR_ARCHITECTURE
$Rev = try { (git -C $RepoRoot rev-parse --short=12 HEAD 2>$null).Trim() } catch { "unknown" }
if ([string]::IsNullOrWhiteSpace($Rev)) { $Rev = "unknown" }
$RunId = (Get-Date).ToUniversalTime().ToString("yyyyMMddTHHmmssZ")
$OutDir = Join-Path $RepoRoot "artifacts\$Rev\$Target\$Arch\$RunId"
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

function Write-ResultJson([string]$Status, [int]$ExitCode, [string]$Notes) {
    $doc = [ordered]@{
        schema_version = 1
        project        = "gpui-c"
        revision       = $Rev
        target         = $Target
        host_os        = "Windows"
        arch           = $Arch
        host_arch      = $HostArch
        gsap_enabled   = ($Gsap -eq "ON")
        run_id         = $RunId
        status         = $Status
        exit_code      = $ExitCode
        notes          = $Notes
        redacted       = $true
    }
    $jsonPath = Join-Path $OutDir "result.json"
    $doc | ConvertTo-Json -Depth 4 | Set-Content -Path $jsonPath -Encoding UTF8
    "# GPUI-C Verification Summary`n`n- Target: ``$Target`` (``$Arch`` on ``$HostArch``)`n- Status: ``$Status`` (exit ``$ExitCode``)`n- Notes: $Notes" |
        Set-Content -Path (Join-Path $OutDir "summary.md") -Encoding UTF8
    Write-Host "[verify.ps1] Report written to: $jsonPath (status=$Status)"
}

if ($Target -eq "android-emulator") {
    $sdk = if ($env:ANDROID_SDK_ROOT) { $env:ANDROID_SDK_ROOT } else { $env:ANDROID_HOME }
    if ([string]::IsNullOrWhiteSpace($sdk) -or -not (Test-Path (Join-Path $sdk "ndk"))) {
        Write-ResultJson -Status "blocked" -ExitCode 2 -Notes "Set ANDROID_SDK_ROOT with licensed Android SDK, NDK, and emulator (see LOCAL_TESTING.md)."
        exit 2
    }
    Write-ResultJson -Status "blocked" -ExitCode 2 -Notes "Android SDK detected; launch disposable AVD and run Gradle assembleDebug per LOCAL_TESTING.md."
    exit 2
}

$cmake = Get-Command cmake -ErrorAction SilentlyContinue
$clang = Get-Command clang -ErrorAction SilentlyContinue
if ($null -eq $cmake -or $null -eq $clang) {
    Write-ResultJson -Status "blocked" -ExitCode 2 -Notes "Windows verification requires CMake >= 3.25 and C23-capable Clang (LLVM/Visual Studio Build Tools)."
    exit 2
}

$BuildDir = Join-Path $RepoRoot "build\windows-$Arch-gsap-$Gsap"
$TargetTriple = if ($Arch -eq "arm64") { "aarch64-pc-windows-msvc" } else { "x86_64-pc-windows-msvc" }

try {
    & cmake -S $RepoRoot -B $BuildDir -G Ninja `
        -DCMAKE_C_COMPILER=clang `
        "-DCMAKE_C_FLAGS=--target=$TargetTriple" `
        -DCMAKE_BUILD_TYPE=Release `
        -DGPUI_ENABLE_GSAP=$Gsap `
        -DGPUI_OFFLINE=ON
    if ($LASTEXITCODE -ne 0) { throw "CMake configure failed" }

    & cmake --build $BuildDir --parallel
    if ($LASTEXITCODE -ne 0) { throw "CMake build failed" }

    $CanExecute = (($Arch -eq "x64" -and $HostArch -match "AMD64|X64") -or ($Arch -eq "arm64" -and $HostArch -match "ARM64"))
    if (-not $CanExecute) {
        Write-ResultJson -Status "blocked" -ExitCode 2 -Notes "Windows $Arch PE binary built cleanly, but native execution is pending on a native Windows $Arch host (host is $HostArch)."
        exit 2
    }

    & ctest --test-dir $BuildDir --output-on-failure
    if ($LASTEXITCODE -ne 0) { throw "CTest failed" }
    & (Join-Path $BuildDir "gui_smoke_runner.exe") --platform win32 --screenshot (Join-Path $OutDir "win32_smoke.ppm")
    if ($LASTEXITCODE -ne 0) { throw "Win32 GUI smoke failed" }

    Write-ResultJson -Status "passed" -ExitCode 0 -Notes "Native Windows $Arch build, CTest, and Win32 GUI smoke passed."
    exit 0
} catch {
    Write-ResultJson -Status "failed" -ExitCode 1 -Notes ("Verification failed: " + $_.Exception.Message)
    exit 1
}
