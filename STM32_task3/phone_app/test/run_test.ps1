# 一键运行 CarView 触摸逻辑离线测试（不需要手机 / 模拟器 / Android SDK 运行时）
# 用法：powershell -ExecutionPolicy Bypass -File run_test.ps1
# 依赖：python（生成桩代码）、JDK 17（javac/java）
$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
$jdk  = 'E:\deepseek_work\android_build\jdk\jdk-17.0.2\bin'   # 与 build_apk.ps1 同一套 JDK

python (Join-Path $here 'make_test.py')
if ($LASTEXITCODE -ne 0) { throw 'make_test.py 失败（需要 python）' }

$out = Join-Path $here 'out'
if (Test-Path $out) { Remove-Item $out -Recurse -Force }
New-Item -ItemType Directory -Force -Path $out | Out-Null

$files = Get-ChildItem (Join-Path $here 'src') -Recurse -Filter *.java | ForEach-Object FullName
& "$jdk\javac.exe" -encoding UTF-8 -d $out @files
if ($LASTEXITCODE -ne 0) { throw 'javac 失败' }
& "$jdk\java.exe" "-Dfile.encoding=UTF-8" -cp $out com.aaei.rc.TestCarView
exit $LASTEXITCODE
