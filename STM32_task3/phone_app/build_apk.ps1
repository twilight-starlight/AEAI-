# 一键编译 CarRC.apk（无需 Android Studio / Gradle）
# 用法：右键"使用 PowerShell 运行"，或 pwsh -File build_apk.ps1
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $MyInvocation.MyCommand.Path      # ...\android_build\app
$build = Split-Path -Parent $root                            # ...\android_build
$jdk   = Join-Path $build 'jdk\jdk-17.0.2'
$bt    = Join-Path $build 'sdk\build-tools\33.0.2'
$aj    = Join-Path $build 'sdk\platforms\android-33\android.jar'
$env:JAVA_HOME = $jdk
$env:PATH = "$jdk\bin;$env:PATH"

$src   = Join-Path $root 'src\com\aaei\rc'
$res   = Join-Path $root 'res'
$out   = Join-Path $root 'out'
$cls   = Join-Path $root 'classes'
$dex   = Join-Path $root 'dex'
$comp  = Join-Path $root 'compiled.zip'

foreach ($p in @($out, $cls, $dex)) {
    if (Test-Path $p) { Remove-Item $p -Recurse -Force }
    New-Item -ItemType Directory -Force -Path $p | Out-Null
}

Write-Host '[1/5] javac ...'
& "$jdk\bin\javac.exe" -source 8 -target 8 -encoding UTF-8 -Xlint:-options `
    -bootclasspath $aj -d $cls (Get-ChildItem "$src\*.java").FullName

Write-Host '[2/5] d8 ...'
& "$jdk\bin\java.exe" -cp "$bt\lib\d8.jar" com.android.tools.r8.D8 --release `
    --lib $aj --min-api 21 --output $dex (Get-ChildItem "$cls\com\aaei\rc\*.class").FullName

Write-Host '[3/5] aapt2 ...'
if (Test-Path $comp) { Remove-Item $comp -Force }
& "$bt\aapt2.exe" compile --dir $res -o $comp
& "$bt\aapt2.exe" link -o "$out\base.apk" -I $aj --manifest "$root\AndroidManifest.xml" `
    --min-sdk-version 21 --target-sdk-version 33 --version-code 1 --version-name 1.0 `
    -R $comp --auto-add-overlay

Write-Host '[4/5] 打包 dex + 对齐 ...'
Push-Location $out
& "$jdk\bin\jar.exe" uf base.apk -C $dex classes.dex
& "$bt\zipalign.exe" -f 4 base.apk aligned.apk
Pop-Location

Write-Host '[5/5] 签名 ...'
$ks = Join-Path $root 'debug.keystore'
if (-not (Test-Path $ks)) {
    & "$jdk\bin\keytool.exe" -genkeypair -keystore $ks -storepass android -keypass android `
        -alias androiddebugkey -keyalg RSA -keysize 2048 -validity 10000 `
        -dname "CN=Android Debug,O=Android,C=US" -noprompt | Out-Null
}
& "$jdk\bin\java.exe" -jar "$bt\lib\apksigner.jar" sign --ks $ks --ks-pass pass:android `
    --key-pass pass:android --out "$out\CarRC.apk" "$out\aligned.apk"
& "$jdk\bin\java.exe" -jar "$bt\lib\apksigner.jar" verify "$out\CarRC.apk"

Write-Host "完成 -> $out\CarRC.apk"
