param([switch]$Configure, [switch]$Test)
$env:INCLUDE = 'D:\ESP_Project\msvc-portable\VC\Tools\MSVC\14.44.35207\include;C:\Program Files (x86)\Windows Kits\10\Include\10.0.26100.0\ucrt;C:\Program Files (x86)\Windows Kits\10\Include\10.0.26100.0\shared;C:\Program Files (x86)\Windows Kits\10\Include\10.0.26100.0\um;C:\Program Files (x86)\Windows Kits\10\Include\10.0.26100.0\winrt;C:\Program Files (x86)\Windows Kits\10\Include\10.0.26100.0\cppwinrt'
$env:LIB = 'D:\ESP_Project\msvc-portable\VC\Tools\MSVC\14.44.35207\lib\x64;C:\Program Files (x86)\Windows Kits\10\Lib\10.0.26100.0\ucrt\x64;C:\Program Files (x86)\Windows Kits\10\Lib\10.0.26100.0\um\x64'
$env:PATH = 'D:\ESP_Project\msvc-portable\VC\Tools\MSVC\14.44.35207\bin\Hostx64\x64;C:\Program Files (x86)\Windows Kits\10\bin\10.0.26100.0\x64;C:\Espressif\tools\ninja\1.12.1;' + $env:PATH
$cmake = 'C:\Espressif\tools\cmake\3.30.2\bin\cmake.exe'
Set-Location 'D:\ESP_Project\voicestick_repo\desktop\windows'
if ($Configure) { & $cmake -S . -B build-msvc -G Ninja; if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE } }
& $cmake --build build-msvc; if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
if ($Test) { & '.\build-msvc\voicestick_windows_tests.exe'; exit $LASTEXITCODE }
