# Copyright 2026 Song Youngwoon
# SPDX-License-Identifier: Apache-2.0
param(
    [string]$SdkRoot = '',
    [string]$JdkRoot = '',
    [string]$NdkVersion = '27.0.12077973',
    [string]$BuildToolsVersion = '35.0.0',
    [int]$PlatformApi = 34,
    [string]$CmakePath = '',
    [switch]$NativeOnly,
    [switch]$SkipNative
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$questRepository = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
if ($NativeOnly -and $SkipNative) { throw 'Choose NativeOnly or SkipNative, not both.' }
if (-not $SdkRoot) {
    foreach ($questCandidate in @($env:ANDROID_SDK_ROOT, $env:ANDROID_HOME, (Join-Path $env:LOCALAPPDATA 'Android\Sdk'))) {
        if ($questCandidate -and (Test-Path -LiteralPath $questCandidate)) { $SdkRoot = $questCandidate; break }
    }
}
if (-not $SdkRoot -or -not (Test-Path -LiteralPath $SdkRoot)) { throw 'Install Android SDK platform 34, build-tools 35.0.0, NDK 27.0.12077973 and CMake 3.22.1 in Android Studio, or pass -SdkRoot.' }
$SdkRoot = (Resolve-Path -LiteralPath $SdkRoot).Path
if (-not $JdkRoot) {
    foreach ($questCandidate in @((Join-Path $env:ProgramFiles 'Android\Android Studio\jbr'), $env:JAVA_HOME)) {
        if ($questCandidate -and (Test-Path -LiteralPath (Join-Path $questCandidate 'bin\javac.exe'))) { $JdkRoot = $questCandidate; break }
    }
}
if (-not $JdkRoot -or -not (Test-Path -LiteralPath (Join-Path $JdkRoot 'bin\javac.exe'))) { throw 'A JDK 17 or newer is required. Use Android Studio jbr or pass -JdkRoot.' }
$questJava = Join-Path $JdkRoot 'bin\java.exe'
$questJavac = Join-Path $JdkRoot 'bin\javac.exe'
$questJar = Join-Path $JdkRoot 'bin\jar.exe'
$questKeytool = Join-Path $JdkRoot 'bin\keytool.exe'
$questNdk = Join-Path $SdkRoot ('ndk\' + $NdkVersion)
$questToolchain = Join-Path $questNdk 'build\cmake\android.toolchain.cmake'
$questBuildTools = Join-Path $SdkRoot ('build-tools\' + $BuildToolsVersion)
$questAndroidJar = Join-Path $SdkRoot ('platforms\android-' + $PlatformApi + '\android.jar')
$questAapt = Join-Path $questBuildTools 'aapt2.exe'
$questD8Jar = Join-Path $questBuildTools 'lib\d8.jar'
$questAlign = Join-Path $questBuildTools 'zipalign.exe'
$questSigner = Join-Path $questBuildTools 'lib\apksigner.jar'
$questCxx = Join-Path $questNdk 'toolchains\llvm\prebuilt\windows-x86_64\sysroot\usr\lib\aarch64-linux-android\libc++_shared.so'
$questStrip = Join-Path $questNdk 'toolchains\llvm\prebuilt\windows-x86_64\bin\llvm-strip.exe'
if (-not $CmakePath) { $CmakePath = Join-Path $SdkRoot 'cmake\3.22.1\bin\cmake.exe' }
$questNinja = Join-Path (Split-Path -Parent $CmakePath) 'ninja.exe'
foreach ($questRequired in @($questJava,$questJavac,$questJar,$questKeytool,$questToolchain,$questAndroidJar,$questAapt,$questD8Jar,$questAlign,$questSigner,$questCxx,$questStrip,$CmakePath,$questNinja)) {
    if (-not (Test-Path -LiteralPath $questRequired -PathType Leaf)) { throw ('Missing Android build tool: ' + $questRequired) }
}
# A deterministic ASCII staging path avoids NDK response-file/path failures on
# Windows desktops whose OneDrive/project folder contains Korean characters.
$questHasher = [System.Security.Cryptography.SHA256]::Create()
try { $questTag = [BitConverter]::ToString($questHasher.ComputeHash([Text.Encoding]::UTF8.GetBytes($questRepository))).Replace('-','').Substring(0,12).ToLowerInvariant() }
finally { $questHasher.Dispose() }
$questWork = Join-Path ([IO.Path]::GetTempPath()) ('link-quest-' + $questTag)
$questSource = Join-Path $questWork 'source'
$questNativeBuild = Join-Path $questWork 'native'
$questOutput = Join-Path $questRepository 'build\quest'
$questPackage = Join-Path $questWork ('package-' + [Guid]::NewGuid().ToString('N'))
$questAssets = Join-Path $questPackage 'assets'
$questClasses = Join-Path $questPackage 'classes'
$questDex = Join-Path $questPackage 'dex'
$questLib = Join-Path $questPackage 'lib\arm64-v8a'
foreach ($questDirectory in @($questSource,$questNativeBuild,$questOutput,$questPackage,$questAssets,$questClasses,$questDex,$questLib)) { New-Item -ItemType Directory -Force -Path $questDirectory | Out-Null }
function Copy-QuestTree([string]$Source, [string]$Destination) {
    New-Item -ItemType Directory -Force -Path $Destination | Out-Null
    & robocopy.exe $Source $Destination /E /NFL /NDL /NJH /NJS /NP /R:1 /W:1 /XD .git build .gradle __pycache__ | Out-Null
    if ($LASTEXITCODE -gt 7) { throw ('Could not stage directory: ' + $Source) }
}
if (-not $SkipNative) {
    Copy-Item -LiteralPath (Join-Path $questRepository 'CMakeLists.txt') -Destination $questSource -Force
    foreach ($questTree in @('native\include','native\src','third_party','android','cmake')) {
        Copy-QuestTree (Join-Path $questRepository $questTree) (Join-Path $questSource $questTree)
    }
    Write-Host 'Building LINK Quest (arm64-v8a, OpenXR, OpenGL ES 3)...'
    # Both the sources and the process working directory must be ASCII for the
    # Windows NDK/CMake host tools. The target ABI fixes pointer width at 8 bytes.
    Push-Location -LiteralPath $questWork
    try {
        & $CmakePath -S (Join-Path $questSource 'android') -B $questNativeBuild -G Ninja "-DCMAKE_MAKE_PROGRAM=$questNinja" "-DCMAKE_TOOLCHAIN_FILE=$questToolchain" '-DANDROID_ABI=arm64-v8a' '-DANDROID_PLATFORM=android-29' '-DANDROID_STL=c++_shared' '-DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON' '-DCMAKE_SIZEOF_VOID_P=8' '-DCMAKE_BUILD_TYPE=Release'
        if ($LASTEXITCODE -ne 0) { throw 'Quest CMake configuration failed.' }
        & $CmakePath --build $questNativeBuild --target link_quest --parallel
        if ($LASTEXITCODE -ne 0) { throw 'Quest native compilation failed.' }
    } finally { Pop-Location }
}
$questNativeCandidates = @(Get-ChildItem -LiteralPath $questNativeBuild -Recurse -File -Filter 'liblink_quest.so')
if ($questNativeCandidates.Count -ne 1) { throw 'Expected one liblink_quest.so. Build without -SkipNative to refresh the native output.' }
$questNativeLibrary = $questNativeCandidates[0].FullName
if ($NativeOnly) { Write-Host ('Native library ready: ' + $questNativeLibrary); return }
Copy-Item -LiteralPath $questNativeLibrary -Destination (Join-Path $questLib 'liblink_quest.so') -Force
Copy-Item -LiteralPath $questCxx -Destination (Join-Path $questLib 'libc++_shared.so') -Force
& $questStrip --strip-unneeded (Join-Path $questLib 'liblink_quest.so')
if ($LASTEXITCODE -ne 0) { throw 'Quest native library stripping failed.' }
# The package's asset list is explicit; stale staging files are never silently
# added. It also lets NativeActivity extract nested world directories reliably.
$questWorldRoot = Join-Path $questRepository 'native\worlds'
$questWorldFiles = @(Get-ChildItem -LiteralPath $questWorldRoot -Recurse -File | Sort-Object FullName)
$questWorldIndex = New-Object System.Collections.Generic.List[string]
foreach ($questFile in $questWorldFiles) {
    $questRelative = $questFile.FullName.Substring($questWorldRoot.Length + 1).Replace('\','/')
    if ($questRelative -match '(^|/)(\.\.|owner-[^/]*|\.git)(/|$)' -or $questFile.Length -gt 16777216) { throw ('World asset is outside the APK profile: ' + $questRelative) }
    $questDestination = Join-Path (Join-Path $questAssets 'worlds') $questRelative.Replace('/','\')
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $questDestination) | Out-Null
    Copy-Item -LiteralPath $questFile.FullName -Destination $questDestination -Force
    $questWorldIndex.Add($questRelative)
}
[IO.File]::WriteAllLines((Join-Path $questAssets 'worlds.index'),$questWorldIndex,[Text.UTF8Encoding]::new($false))
$questLicenses = Join-Path $questAssets 'licenses'
New-Item -ItemType Directory -Force -Path $questLicenses | Out-Null
foreach ($questNotice in @('LICENSE','NOTICE','ASSET_LICENSE.md')) { Copy-Item -LiteralPath (Join-Path $questRepository $questNotice) -Destination $questLicenses -Force }
foreach ($questDependency in @('cgltf','stb_image')) {
    $questLicenseTarget = Join-Path $questLicenses $questDependency
    New-Item -ItemType Directory -Force -Path $questLicenseTarget | Out-Null
    Copy-Item -LiteralPath (Join-Path $questRepository ('third_party\' + $questDependency + '\LICENSE')) -Destination $questLicenseTarget -Force
}
Copy-QuestTree (Join-Path $questRepository 'third_party\voice-notices') (Join-Path $questLicenses 'voice')
$questOpenXrLicense = Join-Path $questLicenses 'openxr'
New-Item -ItemType Directory -Force -Path $questOpenXrLicense | Out-Null
Copy-Item -LiteralPath (Join-Path $questRepository 'third_party\openxr-sdk\LICENSE') -Destination $questOpenXrLicense -Force
Copy-Item -LiteralPath (Join-Path $questRepository 'third_party\openxr-sdk\src\external\jsoncpp\LICENSE') -Destination (Join-Path $questOpenXrLicense 'jsoncpp-LICENSE') -Force
Copy-Item -LiteralPath (Join-Path $questRepository 'third_party\openxr-sdk\src\external\jnipp\LICENSE') -Destination (Join-Path $questOpenXrLicense 'jnipp-LICENSE') -Force
Copy-Item -LiteralPath (Join-Path $questNdk 'NOTICE') -Destination (Join-Path $questLicenses 'android-ndk-libcxx-NOTICE') -Force

Write-Host 'Compiling Android system-font/image bridge and packaging APK...'
$questJavaSources = @(Get-ChildItem -LiteralPath (Join-Path $questRepository 'android\java') -Recurse -File -Filter '*.java' | ForEach-Object FullName)
& $questJavac --release 17 -encoding UTF-8 -classpath $questAndroidJar -d $questClasses @questJavaSources
if ($LASTEXITCODE -ne 0) { throw 'Quest Java compilation failed.' }
$questClassesJar = Join-Path $questPackage 'classes.jar'
& $questJar --create --file $questClassesJar -C $questClasses .
if ($LASTEXITCODE -ne 0) { throw 'Quest Java archive creation failed.' }
& $questJava -cp $questD8Jar com.android.tools.r8.D8 --release --min-api 29 --lib $questAndroidJar --output $questDex $questClassesJar
if ($LASTEXITCODE -ne 0) { throw 'Quest DEX creation failed.' }
$questUnsigned = Join-Path $questPackage 'LINK-Quest-unsigned.apk'
Copy-Item -LiteralPath (Join-Path $questRepository 'android\AndroidManifest.xml') -Destination (Join-Path $questPackage 'AndroidManifest.xml') -Force
& $questAapt link -o $questUnsigned --manifest (Join-Path $questPackage 'AndroidManifest.xml') -I $questAndroidJar --min-sdk-version 29 --target-sdk-version $PlatformApi
if ($LASTEXITCODE -ne 0) { throw 'Quest Android manifest/assets packaging failed.' }
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
$questZip = [IO.Compression.ZipFile]::Open($questUnsigned,[IO.Compression.ZipArchiveMode]::Update)
try {
    [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($questZip,(Join-Path $questDex 'classes.dex'),'classes.dex',[IO.Compression.CompressionLevel]::Optimal) | Out-Null
} finally { $questZip.Dispose() }
# AAPT2 on Windows can store nested asset names with backslashes. Android's
# AssetManager requires ZIP forward slashes. The JDK packer canonicalizes names.
& $questJar --update --file $questUnsigned --no-manifest -C $questPackage assets
if ($LASTEXITCODE -ne 0) { throw 'Quest portable asset packaging failed.' }
# .NET Framework's NoCompression still uses ZIP method 8 (deflate level zero).
# Android extractNativeLibs=false requires true ZIP STORED entries (method 0).
& $questJar --update --file $questUnsigned --no-compress --no-manifest -C $questPackage lib
if ($LASTEXITCODE -ne 0) { throw 'Quest uncompressed native library packaging failed.' }
$questArchiveCheck = [IO.Compression.ZipFile]::OpenRead($questUnsigned)
try {
    foreach ($questEntry in $questArchiveCheck.Entries) {
        if ($questEntry.FullName.Contains('\')) { throw ('Android ZIP entries must use forward slashes: ' + $questEntry.FullName) }
    }
    foreach ($questRelative in $questWorldIndex) {
        if (-not $questArchiveCheck.GetEntry('assets/worlds/' + $questRelative)) { throw ('Missing Android asset entry: ' + $questRelative) }
    }
    foreach ($questLibraryName in @('liblink_quest.so','libc++_shared.so')) {
        $questEntry = $questArchiveCheck.GetEntry('lib/arm64-v8a/' + $questLibraryName)
        if (-not $questEntry -or $questEntry.Length -eq 0 -or $questEntry.CompressedLength -ne $questEntry.Length) { throw ('Native library must be stored uncompressed: ' + $questLibraryName) }
    }
} finally { $questArchiveCheck.Dispose() }


$questAligned = Join-Path $questPackage 'LINK-Quest-aligned.apk'
& $questAlign -f -P 16 4 $questUnsigned $questAligned
if ($LASTEXITCODE -ne 0) { throw 'Quest APK alignment failed.' }
$questSigning = Join-Path $questOutput 'signing'
New-Item -ItemType Directory -Force -Path $questSigning | Out-Null
$questKeystore = Join-Path $questSigning 'debug.keystore'
if (-not (Test-Path -LiteralPath $questKeystore)) {
    & $questKeytool -genkeypair -keystore $questKeystore -storepass android -keypass android -alias androiddebugkey -dname 'CN=LINK Development,O=LINK,C=KR' -keyalg RSA -keysize 2048 -validity 10000
    if ($LASTEXITCODE -ne 0) { throw 'Quest development signing key creation failed.' }
}
$questApk = Join-Path $questPackage 'LINK-Quest-debug.apk'
& $questJava -jar $questSigner sign --ks $questKeystore --ks-key-alias androiddebugkey --ks-pass pass:android --key-pass pass:android --v1-signing-enabled false --v2-signing-enabled true --v3-signing-enabled true --out $questApk $questAligned
if ($LASTEXITCODE -ne 0) { throw 'Quest APK signing failed.' }
& $questJava -jar $questSigner verify --verbose $questApk
if ($LASTEXITCODE -ne 0) { throw 'Quest APK signature verification failed.' }
& $questAlign -c -P 16 4 $questApk
if ($LASTEXITCODE -ne 0) { throw 'Quest signed APK alignment verification failed.' }
$questFinalApk = Join-Path $questOutput 'LINK-Quest-debug.apk'
Copy-Item -LiteralPath $questApk -Destination $questFinalApk -Force
$questApk = $questFinalApk
$questApkHash = (Get-FileHash -LiteralPath $questApk -Algorithm SHA256).Hash.ToLowerInvariant()
[IO.File]::WriteAllText(($questApk + '.sha256'),($questApkHash + '  LINK-Quest-debug.apk' + [Environment]::NewLine),[Text.UTF8Encoding]::new($false))
$questBuildInfo = [ordered]@{ package='org.link.browser'; activity='org.link.browser.LinkActivity'; abi='arm64-v8a'; minimumApi=29; targetApi=$PlatformApi; ndk=$NdkVersion; buildTools=$BuildToolsVersion; worldFiles=$questWorldIndex.Count; worldBytes=($questWorldFiles|Measure-Object Length -Sum).Sum; apkBytes=(Get-Item -LiteralPath $questApk).Length; sha256=$questApkHash; nativeBuild=$questNativeBuild; builtUtc=[DateTime]::UtcNow.ToString('o') }
[IO.File]::WriteAllText((Join-Path $questOutput 'build-info.json'),($questBuildInfo|ConvertTo-Json),[Text.UTF8Encoding]::new($false))
Write-Host ('Quest APK ready: ' + $questApk)
Write-Host 'Install on a USB-debugging-enabled Quest: powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\install-quest.ps1 -Launch'
