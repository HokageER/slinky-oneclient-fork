param([Parameter(Mandatory=$true)][string]$JavaHome)
$repo=Split-Path -Parent $PSScriptRoot
$ErrorActionPreference='Stop'
$work=Join-Path $repo 'build\pylon-input'
New-Item -ItemType Directory -Path $work -Force|Out-Null
& (Join-Path $JavaHome 'bin\javac.exe') --release 8 -d $work (Join-Path $PSScriptRoot 'PylonMouseBridge.java')
if($LASTEXITCODE -ne 0){throw 'Pylon adapter compilation failed'}
$bytes=[IO.File]::ReadAllBytes((Join-Path $work 'local\slinky\input\PylonMouseBridge.class'))
[IO.File]::WriteAllText((Join-Path $repo 'src\engine\jni\pylon_input_bytes.inc'),('static const unsigned char pylon_input_bytes[]={'+(($bytes|ForEach-Object{[string]$_}) -join ',')+'};'),[Text.UTF8Encoding]::new($false))
