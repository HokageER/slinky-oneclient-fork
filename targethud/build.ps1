param([Parameter(Mandatory=$true)][string]$JavaHome, [Parameter(Mandatory=$true)][string]$LwjglClassPath)
$repo=Split-Path -Parent $PSScriptRoot
$ErrorActionPreference='Stop'
$work=Join-Path $repo 'build\targethud'
$classpath=$LwjglClassPath
$classes=Join-Path $work 'classes'
New-Item -ItemType Directory -Path $classes -Force | Out-Null
& (Join-Path $JavaHome 'bin\javac.exe') --release 8 -encoding UTF-8 -cp $classpath -d $classes (Join-Path $PSScriptRoot 'FabricHudMappings.java') (Join-Path $PSScriptRoot 'MyauColor.java') (Join-Path $PSScriptRoot 'MyauMappings.java') (Join-Path $PSScriptRoot 'MyauHud.java') (Join-Path $PSScriptRoot 'MyauTargetHud.java') (Join-Path $PSScriptRoot 'RavenTargetHud.java') (Join-Path $PSScriptRoot 'RavenClickGui.java') (Join-Path $PSScriptRoot 'RavenBedPlates.java') (Join-Path $PSScriptRoot 'RavenHud.java') (Join-Path $PSScriptRoot 'RavenPlayerEsp.java')
if($LASTEXITCODE -ne 0){throw 'TargetHUD Java compilation failed'}
$header=New-Object Text.StringBuilder
$files=Get-ChildItem -LiteralPath (Join-Path $classes 'local\slinky\targethud') -Filter '*.class' -File | Sort-Object Name
foreach($file in $files){
 $id=$file.BaseName.Replace('$','_')
 $bytes=[IO.File]::ReadAllBytes($file.FullName)
 [void]$header.AppendLine(('static const unsigned char hud_'+$id+'[] = {'+(($bytes|ForEach-Object{$_.ToString()}) -join ',')+'};'))
}
[void]$header.AppendLine('static const struct { const char *name; const unsigned char *bytes; unsigned length; } hud_classes[] = {')
foreach($file in $files){$id=$file.BaseName.Replace('$','_');[void]$header.AppendLine(('{"local/slinky/targethud/'+$file.BaseName+'", hud_'+$id+', sizeof hud_'+$id+'},'))}
[void]$header.AppendLine('};')
[IO.File]::WriteAllText((Join-Path $repo 'src\engine\jni\targethud_bytes.inc'),$header.ToString(),[Text.UTF8Encoding]::new($false))
Write-Output ('Embedded '+$files.Count+' TargetHUD Java classes.')
