param([Parameter(Mandatory=$true)][string]$JavaHome, [Parameter(Mandatory=$true)][string]$AsmClassPath)
$repo=Split-Path -Parent $PSScriptRoot
$ErrorActionPreference='Stop'
$work=Join-Path $repo 'build\camera-hooks'
$asm=$AsmClassPath
New-Item -ItemType Directory -Path $work -Force|Out-Null
& (Join-Path $JavaHome 'bin\javac.exe') --release 8 -cp $asm -d $work (Join-Path $PSScriptRoot 'CameraHooks.java')
if($LASTEXITCODE -ne 0){throw 'Camera hook compilation failed'}
$bytes=[IO.File]::ReadAllBytes((Join-Path $work 'local\slinky\camera\CameraHooks.class'))
[IO.File]::WriteAllText((Join-Path $repo 'src\engine\jni\camera_hooks_bytes.inc'),('static const unsigned char camera_hooks_bytes[]={'+(($bytes|ForEach-Object{[string]$_}) -join ',')+'};'),[Text.UTF8Encoding]::new($false))
