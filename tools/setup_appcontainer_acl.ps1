<#
.SYNOPSIS
  設定輕鬆輸入法2027 的 AppContainer / UWP 沙盒權限（ALL APPLICATION PACKAGES）。
#>
param(
    [string]$InstallDir = (Join-Path $PSScriptRoot "..\build\tsf\Release"),
    [string]$UserDataDir = (Join-Path $env:USERPROFILE "AppData\Local\Ez75")
)

$ErrorActionPreference = "Stop"

if (-not (Test-Path -LiteralPath $InstallDir)) {
    throw "找不到程式目錄：$InstallDir"
}

if (-not (Test-Path -LiteralPath $UserDataDir)) {
    New-Item -ItemType Directory -Force -Path $UserDataDir | Out-Null
}

Write-Host "授予 ALL APPLICATION PACKAGES (S-1-15-2-1) 讀取與執行權限：$InstallDir"
icacls.exe "$InstallDir" /grant "*S-1-15-2-1:(OI)(CI)RX" /T | Out-Host
if ($LASTEXITCODE -ne 0) {
    throw "設定 InstallDir ACL 失敗（請以系統管理員身分執行）"
}

Write-Host "授予 ALL APPLICATION PACKAGES (S-1-15-2-1) 讀寫修改權限：$UserDataDir"
icacls.exe "$UserDataDir" /grant "*S-1-15-2-1:(OI)(CI)M" /T | Out-Host
if ($LASTEXITCODE -ne 0) {
    throw "設定 UserDataDir ACL 失敗"
}

Write-Host "完成！Edge、Windows Terminal 與 UWP 應用程式現在可正常載入字典並同步學詞紀錄。"
