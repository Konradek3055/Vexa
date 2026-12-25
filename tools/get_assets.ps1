# Gets the files of the library that assets/vx/library/files.txt names, checks every one by its SHA-256 and puts them into the folder "library" of the engine.
# What is there already is not loaded again, so an interrupted download goes on where it was. Works with the PowerShell and curl of Windows 10 and 11.
param([Parameter(Position = 0, ValueFromRemainingArguments)][string[]]$What, [string]$To = "")
$ErrorActionPreference = "Stop"
$list = Join-Path (Split-Path $PSScriptRoot) "assets\vx\library\files.txt"
$home_ = Join-Path (Split-Path $PSScriptRoot) "library"
$where = Join-Path $home_ "where.txt"
if ($To) {
    $To = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($To)
    New-Item -ItemType Directory -Force $home_, $To | Out-Null
    [IO.File]::WriteAllText($where, $To)
} elseif (Test-Path $where) { $To = ([IO.File]::ReadAllText($where)).Trim() } else { $To = $home_ }

# earlier versions have put it on the disk of the system
$old = if ($env:LOCALAPPDATA) { Join-Path $env:LOCALAPPDATA "Vexa\library" }
if ($old -and (Test-Path $old) -and $old -ne $To) {
    Write-Host "Moving what is in $old to $To"
    New-Item -ItemType Directory -Force $To | Out-Null
    Get-ChildItem $old -Directory | ForEach-Object { if (!(Test-Path (Join-Path $To $_.Name))) { Copy-Item -Recurse $_.FullName $To } }
    Remove-Item -Recurse -Force $old
}

$all = foreach ($l in [IO.File]::ReadAllLines($list)) { if ($l -and $l[0] -ne '#') { $p = $l.Split(' '); [pscustomobject]@{ Sum = $p[0]; Size = [long]$p[1]; Kind = $p[2]; Path = $p[3]; Url = $p[4] } } }
$kinds = [ordered]@{ materials = "material"; models = "model"; skies = "sky" }
if (!$What) {
    Write-Host "The library of VX Engine (CC0, polyhaven.com) -> $To`n"
    $n = 0
    foreach ($k in $kinds.Keys) { $n++; $f = $all | Where-Object Kind -eq $kinds[$k]; Write-Host ("  {0}  {1,-10} {2,5:N0} MB" -f $n, $k, (($f | Measure-Object Size -Sum).Sum / 1MB)) }
    Write-Host ("  4  {0,-10} {1,5:N0} MB" -f "all", (($all | Measure-Object Size -Sum).Sum / 1MB))
    $a = Read-Host "`nWhat do you want? (for example 1 3; Enter: nothing)"
    $What = foreach ($x in ($a -split '[ ,]+')) { switch ($x) { "1" { "materials" } "2" { "models" } "3" { "skies" } "4" { "all" } default { if ($x) { $x } } } }
    if (!$What) { exit 0 }
}
$want = foreach ($w in $What) { if ($w -eq "all") { $kinds.Values } elseif ($kinds.Contains($w)) { $kinds[$w] } else { throw "There is no '$w'. There are: all, $($kinds.Keys -join ', ')" } }
$need = @($all | Where-Object { $want -contains $_.Kind } | Where-Object { $i = Get-Item -LiteralPath (Join-Path $To $_.Path) -ErrorAction SilentlyContinue; !$i -or $i.Length -ne $_.Size })
if (!$need) { Write-Host "Everything is there: $To"; exit 0 }
$mb = ($need | Measure-Object Size -Sum).Sum / 1MB
$drive = [IO.DriveInfo]::new([IO.Path]::GetPathRoot($To))
if ($drive.AvailableFreeSpace / 1MB -lt $mb + 200) { throw ("{0} has too little room: {1:N0} MB are needed" -f $drive.Name, $mb) }
Write-Host ("{0} files, {1:N0} MB -> {2}" -f $need.Count, $mb, $To)

$curl = Join-Path $env:SystemRoot "System32\curl.exe"
if (!(Test-Path $curl)) { $curl = (Get-Command curl.exe -ErrorAction SilentlyContinue).Source }
if (!$curl) { throw "curl.exe is missing (it is a part of Windows since 2018)" }
$bad = @()
for ($at = 0; $at -lt $need.Count; $at += 60) {
    $part = $need[$at..([Math]::Min($at + 59, $need.Count - 1))]
    $config = [IO.Path]::GetTempFileName()
    $lines = foreach ($f in $part) { "url = `"$($f.Url)`""; "output = `"$((Join-Path $To $f.Path).Replace('\', '/')).part`"" }
    [IO.File]::WriteAllLines($config, $lines)
    & $curl --silent --show-error --fail --location --proto "=https" --create-dirs --retry 4 --connect-timeout 15 --parallel --parallel-max 10 --config $config
    Remove-Item $config
    foreach ($f in $part) {
        $to_ = Join-Path $To $f.Path
        if ((Test-Path -LiteralPath "$to_.part") -and (Get-FileHash -LiteralPath "$to_.part" -Algorithm SHA256).Hash -eq $f.Sum) { Move-Item -Force -LiteralPath "$to_.part" $to_ }
        else { Remove-Item -LiteralPath "$to_.part" -ErrorAction SilentlyContinue; $bad += $f.Path }
    }
    Write-Host ("  {0} of {1}" -f [Math]::Min($at + 60, $need.Count), $need.Count)
}
if ($bad) { Write-Host "$($bad.Count) files are missing or not what they should be (the first: $($bad[0])). Start it again: only these are loaded."; exit 1 }
Write-Host "Done. The editor shows them in the panel Library."
