param([Parameter(Mandatory=$true)][string]$JavaHome, [Parameter(Mandatory=$true)][string]$AsmJar)
$repo=Split-Path -Parent $PSScriptRoot
$ErrorActionPreference='Stop'
$work=Join-Path $repo 'build\view-options'
$asm=$AsmJar
$classes=Join-Path $work 'classes'
New-Item -ItemType Directory -Path $classes -Force|Out-Null
& (Join-Path $JavaHome 'bin\javac.exe') --release 8 -cp $asm -d $classes (Join-Path $PSScriptRoot 'ViewOptions.java') (Join-Path $PSScriptRoot 'BuildPayload.java')
if($LASTEXITCODE -ne 0){throw 'View hooks Java compilation failed'}
& (Join-Path $JavaHome 'bin\java.exe') -cp ($classes+';'+$asm) BuildPayload $asm (Join-Path $classes 'local\slinky\view\ViewOptions.class') (Join-Path $repo 'src\engine\jni\view_options_bytes.inc') (Join-Path $work 'payload')
if($LASTEXITCODE -ne 0){throw 'View hooks payload failed'}
