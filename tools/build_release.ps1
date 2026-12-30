<#
.SYNOPSIS
  Build, test, and package Ez75 2027 (x64 + x86 WOW64) Windows release artifacts.
#>
param(
    [string]$Version = "1.0.0",
    [string]$PythonExe = "",
    [string]$CMakeExe = "",
    [string]$CTestExe = "",
    [string]$IsccExe = "",
    [switch]$SkipBuild
)

$ErrorActionPreference = "Stop"
$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$Build64 = Join-Path $RepoRoot "build"
$Build86 = Join-Path $RepoRoot "build-x86"
$DistDir = Join-Path $RepoRoot "dist"
$StageDir = Join-Path $DistDir "stage"

function Find-Tool {
    param([string]$Explicit, [string[]]$Candidates, [string]$CommandName)
    if ($Explicit -and (Test-Path -LiteralPath $Explicit)) {
        return $Explicit
    }
    foreach ($c in $Candidates) {
        if ($c -and (Test-Path -LiteralPath $c)) {
            return $c
        }
    }
    $cmd = Get-Command $CommandName -ErrorAction SilentlyContinue
    if ($cmd -and $cmd.Source -and ($cmd.Source -notlike "*\Microsoft\WindowsApps\*")) {
        return $cmd.Source
    }
    return $null
}

$PythonExe = Find-Tool $PythonExe @(
    "$env:LOCALAPPDATA\Programs\Python\Python312\python.exe",
    "C:\Program Files\Python312\python.exe",
    "C:\Program Files (x86)\Python312\python.exe"
) "python"

$CMakeExe = Find-Tool $CMakeExe @(
    "C:\Program Files\CMake\bin\cmake.exe"
) "cmake"

$CTestExe = Find-Tool $CTestExe @(
    "C:\Program Files\CMake\bin\ctest.exe"
) "ctest"

$IsccExe = Find-Tool $IsccExe @(
    "C:\Program Files (x86)\Inno Setup 6\ISCC.exe",
    "C:\Program Files\Inno Setup 6\ISCC.exe",
    "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe"
) "ISCC"

if (-not $SkipBuild) {
    if (-not $CMakeExe -or -not $CTestExe -or -not $PythonExe) {
        throw "缺少必要工具：cmake / ctest / python"
    }

    # Safely rename any locked eztsf.dll before rebuilding
    $ts = Get-Date -Format "yyyyMMddHHmmss"
    foreach ($dll in @(
        (Join-Path $Build64 "tsf\Release\eztsf.dll"),
        (Join-Path $Build86 "tsf\Release\eztsf.dll")
    )) {
        if (Test-Path -LiteralPath $dll) {
            try {
                $fs = [IO.File]::Open($dll, "Open", "ReadWrite", "None")
                $fs.Close()
            } catch {
                $newName = (Split-Path -Leaf $dll) + ".old.$ts"
                Rename-Item -LiteralPath $dll -NewName $newName
                Write-Host "已將使用中的舊版 DLL 改名為 $newName"
            }
        }
    }

    Write-Host "=== 建置並測試 x64 Release ==="
    & $CMakeExe -S $RepoRoot -B $Build64 -A x64 "-DPython3_EXECUTABLE=$PythonExe"
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & $CMakeExe --build $Build64 --config Release
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & $CTestExe --test-dir $Build64 -C Release --output-on-failure
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

    Write-Host "=== 建置並測試 x86 Release ==="
    & $CMakeExe -S $RepoRoot -B $Build86 -A Win32 "-DPython3_EXECUTABLE=$PythonExe"
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & $CMakeExe --build $Build86 --config Release
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & $CTestExe --test-dir $Build86 -C Release --output-on-failure
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

Write-Host "=== 整理發佈目錄 $StageDir ==="
if (Test-Path -LiteralPath $StageDir) {
    Remove-Item -Recurse -Force -LiteralPath $StageDir
}
New-Item -ItemType Directory -Force -Path (Join-Path $StageDir "x64") | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $StageDir "x86") | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $StageDir "data") | Out-Null

Copy-Item -Force (Join-Path $Build64 "tsf\Release\eztsf.dll") (Join-Path $StageDir "x64\eztsf.dll")
Copy-Item -Force (Join-Path $Build86 "tsf\Release\eztsf.dll") (Join-Path $StageDir "x86\eztsf.dll")
Copy-Item -Force (Join-Path $Build64 "tsf\Release\ezsettings.exe") (Join-Path $StageDir "ezsettings.exe")
Copy-Item -Force (Join-Path $Build64 "tsf\ez75.ico") (Join-Path $StageDir "ez75.ico")
Copy-Item -Force (Join-Path $Build64 "tsf\Release\data\ez75-main.ezdict") (Join-Path $StageDir "data\ez75-main.ezdict")
Copy-Item -Force (Join-Path $Build64 "tsf\Release\data\ez75-zhuyin.ezdict") (Join-Path $StageDir "data\ez75-zhuyin.ezdict")
Copy-Item -Force (Join-Path $Build64 "tsf\Release\data\ez75-lm.ezlm") (Join-Path $StageDir "data\ez75-lm.ezlm")
Copy-Item -Force (Join-Path $RepoRoot "LICENSE") (Join-Path $StageDir "LICENSE")
Copy-Item -Force (Join-Path $RepoRoot "ezphrase.txt") (Join-Path $StageDir "ezphrase.txt")
Copy-Item -Force (Join-Path $RepoRoot "NOTICE.md") (Join-Path $StageDir "NOTICE.md")
Copy-Item -Force (Join-Path $RepoRoot "README.md") (Join-Path $StageDir "README.md")
Copy-Item -Force (Join-Path $RepoRoot "tools\setup_appcontainer_acl.ps1") (Join-Path $StageDir "setup_appcontainer_acl.ps1")

$PortableZip = Join-Path $DistDir "Ez75-2027-Portable-$Version-win.zip"
if (Test-Path -LiteralPath $PortableZip) {
    Remove-Item -Force -LiteralPath $PortableZip
}
Write-Host "=== 打包可攜式壓縮檔 $PortableZip ==="
Compress-Archive -Path (Join-Path $StageDir "*") -DestinationPath $PortableZip -CompressionLevel Optimal

$SetupExe = $null
if ($IsccExe) {
    $IssFile = Join-Path $RepoRoot "tools\installer\ez75-setup.iss"
    Write-Host "=== 編譯 Inno Setup 安裝程式 ($IsccExe) ==="
    & $IsccExe "/DMyAppVersion=$Version" "/DStageDir=$StageDir" "/DOutDir=$DistDir" $IssFile
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    $SetupExe = Join-Path $DistDir "Ez75-2027-Setup-$Version.exe"
} else {
    Write-Warning "未找到 ISCC.exe（Inno Setup 6），僅產出 Portable ZIP 與 SHA256SUMS。"
}

Write-Host "=== 產生 SHA256SUMS ==="
$hashTargets = @(
    @{ Label = "Ez75-2027-Portable-$Version-win.zip"; Path = $PortableZip },
    @{ Label = "x64/eztsf.dll"; Path = (Join-Path $StageDir "x64\eztsf.dll") },
    @{ Label = "x86/eztsf.dll"; Path = (Join-Path $StageDir "x86\eztsf.dll") },
    @{ Label = "ezsettings.exe"; Path = (Join-Path $StageDir "ezsettings.exe") },
    @{ Label = "data/ez75-main.ezdict"; Path = (Join-Path $StageDir "data\ez75-main.ezdict") },
    @{ Label = "data/ez75-zhuyin.ezdict"; Path = (Join-Path $StageDir "data\ez75-zhuyin.ezdict") },
    @{ Label = "data/ez75-lm.ezlm"; Path = (Join-Path $StageDir "data\ez75-lm.ezlm") }
)
if ($SetupExe -and (Test-Path -LiteralPath $SetupExe)) {
    $hashTargets = @(@{ Label = "Ez75-2027-Setup-$Version.exe"; Path = $SetupExe }) + $hashTargets
}

$lines = foreach ($t in $hashTargets) {
    $h = (Get-FileHash -Algorithm SHA256 -LiteralPath $t.Path).Hash.ToLowerInvariant()
    "$h  $($t.Label)"
}
$ShaPath = Join-Path $DistDir "SHA256SUMS"
$utf8NoBom = New-Object System.Text.UTF8Encoding($false)
[IO.File]::WriteAllText($ShaPath, (($lines -join "`n") + "`n"), $utf8NoBom)

Write-Host "=== 發佈產物清單 ==="
$lines | ForEach-Object { Write-Host $_ }
