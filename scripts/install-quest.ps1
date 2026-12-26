# Copyright 2026 Song Youngwoon
# SPDX-License-Identifier: Apache-2.0
param([string]$Apk='',[string]$SdkRoot='',[string]$Serial='',[string]$Address='',[switch]$Launch)
$ErrorActionPreference='Stop'
Set-StrictMode -Version Latest
$questRepository=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
if(-not $Apk){$Apk=Join-Path $questRepository 'build\quest\LINK-Quest-debug.apk'}
if(-not (Test-Path -LiteralPath $Apk -PathType Leaf)){throw 'Build the Quest APK first: powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\build-quest.ps1'}
$Apk=(Resolve-Path -LiteralPath $Apk).Path
if(-not $SdkRoot){foreach($questCandidate in @($env:ANDROID_SDK_ROOT,$env:ANDROID_HOME,(Join-Path $env:LOCALAPPDATA 'Android\Sdk'))){if($questCandidate -and (Test-Path -LiteralPath (Join-Path $questCandidate 'platform-tools\adb.exe'))){$SdkRoot=$questCandidate;break}}}
$questAdb=$null
if($SdkRoot){$questAdb=Join-Path $SdkRoot 'platform-tools\adb.exe'}
if(-not $questAdb -or -not (Test-Path -LiteralPath $questAdb)){ $questAdbCommand=Get-Command adb.exe -ErrorAction SilentlyContinue;if($questAdbCommand){$questAdb=$questAdbCommand.Source}else{throw 'Install Android SDK platform-tools or pass -SdkRoot.'} }
if($Address -and ($Address.Length -gt 2048 -or $Address -notmatch '^link://[A-Za-z0-9._~:/%+\-]+$')){throw 'Address must be a complete LINK address without shell characters, for example link://192.168.0.10:8002/link-game.'}
$questDevicesOutput=@(& $questAdb devices -l)
if($LASTEXITCODE -ne 0){throw 'ADB could not enumerate USB devices.'}
$questDevices=@($questDevicesOutput|Where-Object {$_ -match '^(\S+)\s+device(?:\s|$)'}|ForEach-Object {($_ -split '\s+')[0]})
if(-not $Serial){
    if($questDevices.Count -eq 0){throw 'No authorized Quest is connected. Enable Developer Mode, connect a USB data cable, wear the headset, allow USB debugging, then retry. Use adb devices to check authorization.'}
    if($questDevices.Count -ne 1){throw 'Multiple Android devices are connected. Run scripts/install-quest.ps1 -Serial YOUR_QUEST_SERIAL -Launch.'}
    $Serial=$questDevices[0]
}
if($questDevices -notcontains $Serial){throw 'The selected serial is not an authorized online ADB device.'}
$questTarget=@('-s',$Serial)
$questManufacturer=((& $questAdb @questTarget shell getprop ro.product.manufacturer) -join '').Trim()
if($LASTEXITCODE -ne 0 -or $questManufacturer -notmatch '^(Oculus|Meta)$'){throw 'The selected ADB device is not recognized as a Meta Quest headset. Connect the Quest or select its serial explicitly.'}

Write-Host ('Installing LINK Browser on device ' + $Serial + '...')
& $questAdb @questTarget install -r $Apk
if($LASTEXITCODE -ne 0){throw 'Quest installation failed. If an existing LINK APK uses another signing key, keep its data and use the original key or resolve the signing conflict manually; this script does not uninstall apps.'}
if($Launch){
    $questLaunchArguments=@('shell','am','start','-n','org.link.browser/org.link.browser.LinkActivity')
    if($Address){$questLaunchArguments+=@('-a','android.intent.action.VIEW','-d',$Address)}
    & $questAdb @questTarget @questLaunchArguments
    if($LASTEXITCODE -ne 0){throw 'Installed successfully, but could not launch the Quest activity.'}
}
Write-Host 'LINK Browser is installed. On Quest, open Applications / Unknown Sources / LINK Browser.'
