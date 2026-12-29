# GPUI-C Windows Environment Doctor (Read-Only — Zero Silent Installations)
# Distinguishes build capability (x64 & ARM64 cross-compile) from native execution capability.
[CmdletBinding()]
param()

$ErrorActionPreference = "Stop"
$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$HostArch = $env:PROCESSOR_ARCHITECTURE
if ([string]::IsNullOrWhiteSpace($HostArch)) { $HostArch = [System.Runtime.InteropServices.RuntimeInformation]::OSArchitecture.ToString() }

function Test-Tool([string]$Name) {
    $cmd = Get-Command $Name -ErrorAction SilentlyContinue
    if ($null -eq $cmd) { return "MISSING" }
    return $cmd.Source
}

Write-Host "=================================================================="
Write-Host " GPUI-C Windows Environment Doctor (Read-Only Capability Check)"
Write-Host "=================================================================="
Write-Host "Host OS           : Windows"
Write-Host "Host Architecture : $HostArch"
Write-Host "Repo Validated    : $(Test-Path (Join-Path $RepoRoot 'CMakeLists.txt'))"
Write-Host ""
Write-Host "--- Toolchain ---"
Write-Host ("  {0,-18} : {1}" -f "cmake", (Test-Tool "cmake"))
Write-Host ("  {0,-18} : {1}" -f "ninja", (Test-Tool "ninja"))
Write-Host ("  {0,-18} : {1}" -f "clang", (Test-Tool "clang"))
Write-Host ("  {0,-18} : {1}" -f "cl", (Test-Tool "cl"))
Write-Host ("  {0,-18} : {1}" -f "python", (Test-Tool "python"))
Write-Host ("  {0,-18} : {1}" -f "docker", (Test-Tool "docker"))
Write-Host ""
Write-Host "--- Build vs. Execution Capability ---"
$x64Exec = if ($HostArch -match "AMD64|X64") { "READY (native x64)" } else { "EMULATED_OR_PENDING ($HostArch)" }
$arm64Exec = if ($HostArch -match "ARM64") { "READY (native ARM64)" } else { "PENDING (requires native Windows ARM64 host; cross-compile allowed on x64)" }
Write-Host "  Windows x64   | Build: READY (with Clang/MSVC + Windows SDK) | Exec: $x64Exec"
Write-Host "  Windows ARM64 | Build: READY (cross-compile allowed on x64)  | Exec: $arm64Exec"
Write-Host "  Android AVD   | Build: requires ANDROID_SDK_ROOT + NDK       | Exec: requires WHPX/AEHD emulator"
Write-Host ""
Write-Host "Next steps:"
Write-Host "  pwsh -File ./tools/verify.ps1 -Target windows -Arch x64"
Write-Host "  pwsh -File ./tools/verify.ps1 -Target windows -Arch arm64"
Write-Host "  pwsh -File ./tools/verify.ps1 -Target android-emulator"
