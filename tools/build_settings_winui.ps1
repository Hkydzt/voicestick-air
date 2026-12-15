param([switch]$Clean)

$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$proj = Join-Path $repo 'desktop\windows-winui\VoiceStick.Settings\VoiceStick.Settings.csproj'
$dotnet = 'D:\ESP_Project\dotnet-sdk8\dotnet.exe'
if (-not (Test-Path $dotnet)) { $dotnet = (Get-Command dotnet).Source }

$env:DOTNET_CLI_HOME = 'D:\ESP_Project\.dotnet-home'
$env:NUGET_PACKAGES = 'D:\ESP_Project\.nuget\packages'
$env:DOTNET_CLI_TELEMETRY_OPTOUT = '1'

if ($Clean) { & $dotnet clean $proj -c Release -p:Platform=x64 | Out-Null }
& $dotnet build $proj -c Release -r win-x64 --self-contained true -p:Platform=x64 -v:minimal
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$bin = Join-Path $repo 'desktop\windows-winui\VoiceStick.Settings\bin\x64\Release\net8.0-windows10.0.19041.0\win-x64'
$out = Join-Path $repo 'desktop\windows\build-msvc\winui-settings'
if (Test-Path $out) { Remove-Item -Recurse -Force $out }
New-Item -ItemType Directory -Path $out | Out-Null
Copy-Item (Join-Path $bin '*') $out -Recurse -Force
Write-Host "WinUI 3 settings published: $out"
