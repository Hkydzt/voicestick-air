param(
    [string]$LogPath = ""
)
$ErrorActionPreference = 'Stop'
if ([string]::IsNullOrWhiteSpace($LogPath)) {
    $LogPath = Join-Path $env:LOCALAPPDATA 'VoiceStick\VoiceStickApp.log'
}
if (-not (Test-Path $LogPath)) {
    Write-Host "找不到日志: $LogPath" -ForegroundColor Red
    Write-Host "请先启动 VoiceStick 客户端并连接设备、开启姿态控制。" -ForegroundColor Yellow
    exit 1
}
$names = @('左倾', '右倾', '前倾', '后倾')
Write-Host "=== VoiceStick 姿态实时数据 ===" -ForegroundColor Cyan
Write-Host "监听: $LogPath" -ForegroundColor DarkGray
Write-Host "说明: ax/ay/az=原始加速度(g); dX/dY/dZ=相对静止基准的偏移; dX 主导=左右, dZ 主导=前后" -ForegroundColor DarkGray
Write-Host "按 Ctrl+C 退出。现在可以左右/前后倾斜设备观察数值变化。" -ForegroundColor DarkGray
Write-Host ""
Get-Content -Path $LogPath -Wait -Tail 1 | ForEach-Object {
    $line = $_.ToString()
    if ($line -match 'TILTRAW ax=(-?[\d.]+) ay=(-?[\d.]+) az=(-?[\d.]+) dx=(-?[\d.]+) dy=(-?[\d.]+) dz=(-?[\d.]+)') {
        $ax=[double]$Matches[1]; $ay=[double]$Matches[2]; $az=[double]$Matches[3]
        $dx=[double]$Matches[4]; $dy=[double]$Matches[5]; $dz=[double]$Matches[6]
        $axis = if ([math]::Abs($dx) -ge [math]::Abs($dz)) { '左右' } else { '前后' }
        $col = if ([math]::Abs($dx) -ge 0.40 -or [math]::Abs($dz) -ge 0.40) { 'Green' } else { 'Gray' }
        $ts = Get-Date -Format 'HH:mm:ss.fff'
        Write-Host ("{0}  ax={1,5:N2} ay={2,5:N2} az={3,5:N2}  |  dX={4,5:N2} dY={5,5:N2} dZ={6,5:N2}   [{7}]" -f $ts,$ax,$ay,$az,$dx,$dy,$dz,$axis) -ForegroundColor $col
    }
    elseif ($line -match 'tilt dir=(\d)') {
        $i = [int]$Matches[1]
        Write-Host ("         >>> 触发: " + $names[$i]) -ForegroundColor Yellow
    }
}
