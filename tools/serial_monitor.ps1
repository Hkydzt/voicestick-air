param(
    [string]$Port = "COM24",
    [int]$Baud = 115200
)
$ErrorActionPreference = 'SilentlyContinue'
$p = New-Object System.IO.Ports.SerialPort $Port, $Baud, 'None', 8, 'One'
$p.ReadTimeout = 500
try {
    $p.Open()
} catch {
    Write-Host "无法打开 $Port : $($_.Exception.Message)" -ForegroundColor Red
    Write-Host "请确认设备已插 USB、端口号正确（设备管理器看 COMx）。" -ForegroundColor Yellow
    exit 1
}
Write-Host "=== 监听 $Port @ $Baud (Ctrl+C 退出) ===" -ForegroundColor Cyan
Write-Host "（USB Serial/JTAG 调试口；波特率对 CDC 不敏感，115200 即可）" -ForegroundColor DarkGray
try {
    while ($true) {
        $line = $p.ReadLine()
        if ($line) { Write-Host $line }
    }
} finally {
    $p.Close()
}
