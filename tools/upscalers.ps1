# Fetches the upscalers of AMD and Intel from their own repositories into a folder: tools\upscalers.ps1 out\VXEngine\upscalers
# Fixed versions, checked by their SHA-256. The licences of both allow passing the files on unchanged, together with the licence texts.
param([Parameter(Mandatory)][string]$To, [string]$Cache = "$PSScriptRoot\..\library\upscalers")
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
$amd = "https://raw.githubusercontent.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/7539ae8b6568ad29ed78a753404351daf3b5cca7/Kits/FidelityFX/signedbin"
$intel = "https://raw.githubusercontent.com/intel/xess/de0fb9c1c510661c571164e1418ceca8101dab69/bin"
$files = @(
    @("$amd/amd_fidelityfx_loader_dx12.dll", "e2191d3c0828be45eb8affd4e3ec0378f2293adc345b772a7170edcf3b021ecb"),
    @("$amd/amd_fidelityfx_upscaler_dx12.dll", "aad4fccccb29084a655f9a4f9f613bd22c8c03fb4a0f8840148cc6543b4ccace"),
    @("$amd/amd_fidelityfx_framegeneration_dx12.dll", "e6843252f58b0341a0d80f6a20bc0d840643ee95bc48c22cac08745344577bb6"),
    @("$intel/libxess.dll", "251659dd84a3e84de67c886a4186e01f3eca49b00641906fe38bb6b807e5d5b7"))
New-Item -ItemType Directory -Force $To, $Cache | Out-Null
# earlier versions kept them on the disk of the system
$old = "$env:LOCALAPPDATA\Vexa\upscalers"
if ($env:LOCALAPPDATA -and (Test-Path $old)) { Get-ChildItem $old -File | Copy-Item -Force -Destination $Cache; Remove-Item -Recurse -Force $old }
foreach ($f in $files) {
    $name = Split-Path $f[0] -Leaf
    $here = Join-Path $Cache $name
    if (!(Test-Path $here) -or (Get-FileHash $here -Algorithm SHA256).Hash -ne $f[1]) {
        # a server that is busy for a moment is no reason to go without
        for ($try = 1; ; $try++) {
            try { Invoke-WebRequest -UseBasicParsing $f[0] -OutFile "$here.part"; break }
            catch { if ($try -ge 5) { throw }; Start-Sleep -Seconds (3 * $try) }
        }
        if ((Get-FileHash "$here.part" -Algorithm SHA256).Hash -ne $f[1]) { Remove-Item "$here.part"; throw "$name is not the file it should be" }
        Move-Item -Force "$here.part" $here
    }
    Copy-Item -Force $here $To
}
$root = Split-Path $PSScriptRoot
Copy-Item -Force "$root\third_party\fsr\LICENSE.md" "$To\FSR-LICENSE.md"
Copy-Item -Force "$root\third_party\xess\LICENSE.txt" "$To\XeSS-LICENSE.txt"
Copy-Item -Force "$root\third_party\xess\third-party-programs.txt" "$To\XeSS-third-party-programs.txt"
