param(
    [Parameter(Mandatory=$true)][string]$ConversionTools,
    [string]$Adapter = "",
    [string]$Output = (Join-Path $PSScriptRoot "Beijing_Bus_Honor_Stickers.scs")
)
$ErrorActionPreference = 'Stop'
$tools = (Resolve-Path -LiteralPath $ConversionTools).Path
if (-not (Test-Path -LiteralPath (Join-Path $tools 'convert.cmd'))) {
    throw "Specify the extracted SCS Conversion Tools folder containing convert.cmd."
}
# Work in an isolated copy: never overwrite the user's existing tools/base/cache.
$tempRoot = Join-Path ([System.IO.Path]::GetTempPath()) ("bj-sticker-" + [guid]::NewGuid())
New-Item -ItemType Directory -Path $tempRoot | Out-Null
Get-ChildItem -LiteralPath $tools -Force | Where-Object {
    $_.Name -notin @('base','rsrc','extra_mount.txt','mass_convert.log')
} | ForEach-Object {
    Copy-Item -LiteralPath $_.FullName -Destination $tempRoot -Recurse
}
$base = Join-Path $tempRoot 'base'
New-Item -ItemType Directory -Path $base | Out-Null
Copy-Item -Path (Join-Path $PSScriptRoot 'scs_source\*') -Destination $base -Recurse
Push-Location $tempRoot
try {
    & .\convert.cmd
    if ($LASTEXITCODE -ne 0) { throw "Conversion failed; see $tempRoot\mass_convert.log" }
} finally { Pop-Location }
$cache = Join-Path $tempRoot 'rsrc\base\@cache'
$modelDir = Join-Path $cache "vehicle\truck\upgrade\bj_honor_sticker"
foreach ($name in @('worker_pioneer','quality_service')) {
    foreach($ext in @('pmd','pmg','dds','tobj')) {
        if (-not (Test-Path -LiteralPath (Join-Path $modelDir "$name.$ext"))) {
            throw "No $name.$ext generated. Inspect $tempRoot\mass_convert.log."
        }
    }
}
if ($Adapter) {
    $adapterPath = (Resolve-Path -LiteralPath $Adapter).Path
    if (-not (Test-Path -LiteralPath (Join-Path $adapterPath 'def'))) {
        throw "Adapter must contain a def folder generated for the actual vehicle."
    }
    Copy-Item -LiteralPath (Join-Path $adapterPath 'def') -Destination $cache -Recurse
}
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'manifest.sii'),(Join-Path $PSScriptRoot 'mod_description.txt') -Destination $cache
if (Test-Path -LiteralPath $Output) { throw "Output already exists: $Output" }
Add-Type -AssemblyName System.IO.Compression.FileSystem
[System.IO.Compression.ZipFile]::CreateFromDirectory($cache,$Output,[System.IO.Compression.CompressionLevel]::NoCompression,$false)
Write-Host "Created $Output"
if (-not $Adapter) { Write-Warning 'Resource-only SCS archive: no vehicle accessory menu entry until an adapter is added.' }
Write-Host "Conversion workspace and log retained: $tempRoot"
