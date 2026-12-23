# Signs the Windows files of a release. Works only when both variables are there; without them the build stays unsigned:
#   VEXA_CODESIGN_PFX (base64 of the .pfx), VEXA_CODESIGN_PASSWORD
#
#   windows.ps1 prepare        the key goes into the store of this user (not exportable); sets VEXA_SIGN for the next steps
#   windows.ps1 sign  files…   SHA-256 with the time of a public time server
#   windows.ps1 verify files…  signtool verify /pa /v, and it must be the certificate of packaging/signing/windows.cer
#   windows.ps1 finish         removes the key and the trust again
#
# The certificate is self-signed: Windows shows who signed a file and that nobody changed it, but SmartScreen does not trust it
# by itself. For `verify` the certificate is trusted on the build machine only; the installer never touches the store of a user.
param([Parameter(Mandatory)][ValidateSet("prepare", "sign", "verify", "finish")][string]$Do, [Parameter(ValueFromRemainingArguments)][string[]]$Files)
$ErrorActionPreference = "Stop"
$public = New-Object Security.Cryptography.X509Certificates.X509Certificate2 (Join-Path $PSScriptRoot "windows.cer")
$thumb = $public.Thumbprint

function Signtool {
    $found = Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\bin\*\x64\signtool.exe" -ErrorAction SilentlyContinue | Sort-Object { [version]$_.Directory.Parent.Name } | Select-Object -Last 1
    if (!$found) { throw "signtool.exe is not here (Windows SDK)" }
    $found.FullName
}

switch ($Do) {
    "prepare" {
        if (!$env:VEXA_CODESIGN_PFX -or !$env:VEXA_CODESIGN_PASSWORD) { Write-Host "No certificate given: this build stays unsigned."; exit 0 }
        $dir = Join-Path ([IO.Path]::GetTempPath()) ([Guid]::NewGuid())
        New-Item -ItemType Directory $dir | Out-Null
        try {
            $pfx = Join-Path $dir "k.pfx"
            [IO.File]::WriteAllBytes($pfx, [Convert]::FromBase64String(($env:VEXA_CODESIGN_PFX -replace "\s", "")))
            $pass = ConvertTo-SecureString $env:VEXA_CODESIGN_PASSWORD -AsPlainText -Force
            $got = Import-PfxCertificate -FilePath $pfx -CertStoreLocation Cert:\CurrentUser\My -Password $pass | Where-Object HasPrivateKey
        } finally { Remove-Item $dir -Recurse -Force }
        if (!($got | Where-Object Thumbprint -eq $thumb)) { throw "the key in the secret does not belong to packaging/signing/windows.cer" }
        Import-Certificate -FilePath (Join-Path $PSScriptRoot "windows.cer") -CertStoreLocation Cert:\LocalMachine\Root | Out-Null
        Write-Host "Signing as $($public.Subject), $thumb, valid until $($public.NotAfter.ToString('yyyy-MM-dd'))"
        if ($env:GITHUB_ENV) { Add-Content $env:GITHUB_ENV "VEXA_SIGN=1" }
        if ($env:GITHUB_OUTPUT) { Add-Content $env:GITHUB_OUTPUT "signed=true" }
    }
    "sign" {
        $tool = Signtool
        foreach ($f in $Files) {
            $done = $false
            foreach ($server in "http://timestamp.digicert.com", "http://timestamp.sectigo.com", "http://timestamp.globalsign.com/tsa/r6advanced1") {
                & $tool sign /q /sha1 $thumb /fd sha256 /tr $server /td sha256 /d "Vexa" /du "https://github.com/Konradek3055/Vexa" $f
                if ($LASTEXITCODE -eq 0) { $done = $true; break }
                Start-Sleep 3
            }
            if (!$done) {
                Write-Host "::warning::No time server answered: $f is signed without a time (good until the certificate ends)."
                & $tool sign /q /sha1 $thumb /fd sha256 /d "Vexa" $f
                if ($LASTEXITCODE) { throw "could not sign $f" }
            }
            Write-Host "signed: $f"
        }
        exit 0
    }
    "verify" {
        $tool = Signtool
        if (!$Files) { throw "nothing to verify" }
        foreach ($f in $Files) {
            & $tool verify /pa /v $f
            if ($LASTEXITCODE) { throw "the signature of $f is not valid" }
            $by = (Get-AuthenticodeSignature $f).SignerCertificate.Thumbprint
            if ($by -ne $thumb) { throw "$f is signed by another certificate: $by" }
        }
        exit 0
    }
    "finish" {
        foreach ($store in "Cert:\CurrentUser\My", "Cert:\LocalMachine\Root") { if (Test-Path "$store\$thumb") { Remove-Item "$store\$thumb" -Force -ErrorAction SilentlyContinue } }
        exit 0
    }
}
