# Builds the program, runs all tests and puts everything for a release on GitHub into
# build\dist\<version>: the program as a ZIP, the source code of the libraries, and checksums.
# Nothing is uploaded.
param([switch]$SkipTests)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$root = Split-Path $PSScriptRoot
Set-Location $root

function Invoke-Step([string]$title, [scriptblock]$command) {
    Write-Host "== $title" -ForegroundColor Cyan
    & $command
    if ($LASTEXITCODE -ne 0) { throw "$title fehlgeschlagen (Code $LASTEXITCODE)" }
}

$cmakeLists = Get-Content CMakeLists.txt -Raw
if ($cmakeLists -notmatch 'project\(HikViewPC VERSION ([\d.]+)') { throw 'Keine Version in CMakeLists.txt' }
$version = $Matches[1]

# The source code that is passed on has to be that of the libraries in the package.
$list = Get-Content scripts\library-sources.txt | Where-Object { $_ -match '^[0-9a-f]{64} ' }
$vlc = [regex]::Match((Get-Content cmake\LibVLC.cmake -Raw), 'LIBVLC_VERSION ([\d.]+)').Groups[1].Value
$qt = [regex]::Match((Get-Content CMakePresets.json -Raw), 'CMAKE_PREFIX_PATH": "[^"]*?/(\d+\.\d+\.\d+)/').Groups[1].Value
foreach ($name in "vlc-$vlc.tar", "qtbase-everywhere-src-$qt.tar") {
    if (-not ($list -match [regex]::Escape($name))) { throw "scripts\library-sources.txt passt nicht: $name fehlt" }
}

# What is new in this version becomes the description of the release.
$notes = foreach ($file in 'CHANGELOG.en.md', 'CHANGELOG.md') {
    $text = [IO.File]::ReadAllText("$root\$file") -replace "`r", ''
    $section = [regex]::Match($text, "(?ms)^## \[$([regex]::Escape($version))\][^\n]*\n(.*?)(?=^## \[|\z)")
    if (-not $section.Groups[1].Value.Trim()) { throw "Kein Abschnitt fuer $version in $file" }
    $section.Groups[1].Value.Trim()
}

Invoke-Step 'Konfigurieren' { cmake --preset release }
Invoke-Step 'Bauen' { cmake --build --preset release }
if (-not $SkipTests) {
    Write-Host 'Bitte Maus und Tastatur etwa eine Minute nicht benutzen, die Tests brauchen den Fokus.'
    Invoke-Step 'Tests' { ctest --preset release }
}

Write-Host '== Zusammenstellen' -ForegroundColor Cyan
$out = Join-Path $root "build\dist\$version"
$name = "HikView-PC-$version-win64"
$stage = Join-Path $out $name
if (Test-Path $out) { Remove-Item $out -Recurse -Force } # only ever holds what this script makes
New-Item -ItemType Directory -Force $stage, "$stage\resources" | Out-Null
$bin = 'build\release\bin'
Copy-Item "$bin\HikViewPC.exe" $stage
Copy-Item "$bin\*.dll" $stage -Exclude 'Qt6Test.dll'
Get-ChildItem $bin -Directory | Copy-Item -Destination $stage -Recurse
Get-ChildItem $stage -Directory -Recurse | Where-Object { -not (Get-ChildItem $_.FullName) } | Remove-Item
Copy-Item README.md, README.en.md, CHANGELOG.md, CHANGELOG.en.md, LICENSE, THIRD_PARTY_NOTICES.md $stage
Copy-Item docs, licenses $stage -Recurse
Copy-Item resources\HikView-PC.svg "$stage\resources"

$cache = Join-Path $root 'build\library-sources'
New-Item -ItemType Directory -Force $cache | Out-Null
$sources = foreach ($line in $list) {
    $hash, $url = $line -split ' ', 2
    $file = Join-Path $cache (Split-Path $url -Leaf)
    if (-not (Test-Path $file) -or (Get-FileHash $file).Hash -ne $hash) {
        Invoke-Step "Quellcode laden: $url" { curl.exe --fail --location --silent --show-error --output $file $url }
        if ((Get-FileHash $file).Hash -ne $hash) { throw "Falsche Pruefsumme: $file" }
    }
    Split-Path $file -Leaf
}

$zip = "$name.zip"
$sourceZip = "HikView-PC-$version-library-sources.zip"
Push-Location $out
Invoke-Step $zip { cmake -E tar cf $zip --format=zip $name }
Pop-Location
Push-Location $cache
Invoke-Step $sourceZip { cmake -E tar cf "$out\$sourceZip" --format=zip $sources }
Pop-Location
Remove-Item $stage -Recurse -Force
$sums = foreach ($file in $zip, $sourceZip) { "$((Get-FileHash "$out\$file").Hash.ToLower())  $file" }
[IO.File]::WriteAllText("$out\SHA256SUMS.txt", ($sums -join "`n") + "`n")

[IO.File]::WriteAllText("$out\RELEASE_NOTES.md", ($notes -join "`n`n---`n`n") + "`n")

Write-Host "`nFertig: $out" -ForegroundColor Green
Get-ChildItem $out | ForEach-Object { '{0,8:N1} MB  {1}' -f ($_.Length / 1MB), $_.Name }
Write-Host "`nAuf GitHub ein Release mit dem Tag v$version anlegen und beide ZIPs und SHA256SUMS.txt anhaengen.`nText fuer die Beschreibung: RELEASE_NOTES.md"
