#!/usr/bin/env pwsh
# Regenerate the LVGL CJK subset fonts used by firmware/boards/shared/ui_status.
#
# Usage:
#   pwsh -File firmware/boards/shared/ui_status/fonts/build_fonts.ps1
#
# Fixed UI subset = ASCII 0x20-0x7F + every non-whitespace character in ui_charset.txt.
# Dynamic-text fallback = GB2312 level-1 common hanzi (3755 chars) from ui_common_charset.txt.
# The fixed fonts carry the common font as their LVGL fallback, so runtime text
# (ASR draft / partial transcript / output title) never renders as empty boxes.
# Add new fixed UI copy to ui_charset.txt and re-run this script.
# Requires Node.js (npx) so lv_font_conv 1.5.x can be fetched on demand.

[CmdletBinding()]
param(
    [string]$RepoRoot = ''
)

$ErrorActionPreference = 'Stop'
$FontDir = $PSScriptRoot

if (-not $RepoRoot) {
    $RepoRoot = (Resolve-Path (Join-Path $FontDir '..\..\..\..\..')).Path
}

$SerifFont = Join-Path $RepoRoot 'design\ui-preview\fonts\NotoSerifSC-Regular.ttf'
$SansFont = Join-Path $RepoRoot 'firmware\managed_components\lvgl__lvgl\tests\src\test_files\fonts\noto\NotoSansSC-Regular.ttf'
$CharsetFile = Join-Path $FontDir 'ui_charset.txt'
$CommonCharsetFile = Join-Path $FontDir 'ui_common_charset.txt'

foreach ($path in @($SerifFont, $SansFont, $CharsetFile, $CommonCharsetFile)) {
    if (-not (Test-Path -LiteralPath $path)) {
        throw "missing input: $path"
    }
}

function Read-Charset {
    param([Parameter(Mandatory = $true)][string]$Path)
    $text = Get-Content -LiteralPath $Path -Raw -Encoding utf8
    $joined = ($text -split "\r?\n" | Where-Object { $_ -notmatch '^\s*#' }) -join ''
    $out = ''
    foreach ($ch in $joined.ToCharArray()) {
        if ([char]::IsWhiteSpace($ch)) { continue }
        if ($out.IndexOf($ch) -lt 0) { $out += $ch }
    }
    if ($out.Length -eq 0) {
        throw "$Path contains no characters"
    }
    return $out
}

$symbols = Read-Charset -Path $CharsetFile
$commonSymbols = Read-Charset -Path $CommonCharsetFile

Write-Host ('Fixed UI character set: {0} unique characters' -f $symbols.Length)
Write-Host ('Common fallback character set: {0} unique characters' -f $commonSymbols.Length)

function Invoke-LvFontConv {
    param(
        [Parameter(Mandatory = $true)][string]$SourceFont,
        [Parameter(Mandatory = $true)][int]$Size,
        [Parameter(Mandatory = $true)][int]$Bpp,
        [Parameter(Mandatory = $true)][string]$FontName,
        [Parameter(Mandatory = $true)][string]$OutputName,
        [Parameter(Mandatory = $true)][string]$Symbols,
        [string]$Fallback = ''
    )

    $outputPath = Join-Path $FontDir $OutputName
    Write-Host ('==> {0} ({1} px, {2} bpp) from {3}' -f $FontName, $Size, $Bpp, (Split-Path -Leaf $SourceFont))

    $npxArgs = @(
        '--yes', 'lv_font_conv',
        '--font', $SourceFont,
        '--size', "$Size",
        '--bpp', "$Bpp",
        '--format', 'lvgl',
        '--lv-include', 'lvgl.h',
        '--lv-font-name', $FontName,
        '--range', '0x20-0x7F',
        '--symbols', $Symbols,
        '--output', $outputPath
    )
    if ($Fallback) {
        $npxArgs += @('--lv-fallback', $Fallback)
    }
    & npx @npxArgs

    if ($LASTEXITCODE -ne 0) {
        throw "lv_font_conv failed for $FontName (exit $LASTEXITCODE)"
    }
    if (-not (Test-Path -LiteralPath $outputPath)) {
        throw "lv_font_conv did not produce $outputPath"
    }
    Write-Host ('    wrote {0} ({1:N0} bytes)' -f $outputPath, (Get-Item -LiteralPath $outputPath).Length)
}

# Fallback fonts first: these are plain glyph sets with no fallback of their own.
# 1 bpp at 24 px keeps the rarely-used status fallback small; 4 bpp at 9/10 px
# matches the anti-aliasing of the body fonts that reference them.
Invoke-LvFontConv -SourceFont $SerifFont -Size 24 -Bpp 1 -FontName 'ui_font_serif_24_cjk' -OutputName 'ui_font_serif_24_cjk.c' -Symbols $commonSymbols
Invoke-LvFontConv -SourceFont $SansFont  -Size 10 -Bpp 4 -FontName 'ui_font_sans_10_cjk'  -OutputName 'ui_font_sans_10_cjk.c'  -Symbols $commonSymbols
Invoke-LvFontConv -SourceFont $SansFont  -Size 9  -Bpp 4 -FontName 'ui_font_sans_9_cjk'   -OutputName 'ui_font_sans_9_cjk.c'   -Symbols $commonSymbols
Invoke-LvFontConv -SourceFont $SansFont  -Size 12 -Bpp 4 -FontName 'ui_font_sans_12_cjk'  -OutputName 'ui_font_sans_12_cjk.c'  -Symbols $commonSymbols

Invoke-LvFontConv -SourceFont $SerifFont -Size 24 -Bpp 4 -FontName 'ui_font_serif_24' -OutputName 'ui_font_serif_24.c' -Symbols $symbols -Fallback 'ui_font_serif_24_cjk'
Invoke-LvFontConv -SourceFont $SerifFont -Size 12 -Bpp 4 -FontName 'ui_font_serif_12' -OutputName 'ui_font_serif_12.c' -Symbols $symbols -Fallback 'ui_font_sans_12_cjk'
Invoke-LvFontConv -SourceFont $SansFont  -Size 10 -Bpp 4 -FontName 'ui_font_sans_10'  -OutputName 'ui_font_sans_10.c'  -Symbols $symbols -Fallback 'ui_font_sans_10_cjk'
Invoke-LvFontConv -SourceFont $SansFont  -Size 9  -Bpp 4 -FontName 'ui_font_sans_9'   -OutputName 'ui_font_sans_9.c'   -Symbols $symbols -Fallback 'ui_font_sans_9_cjk'

Write-Host 'Font build complete.'
