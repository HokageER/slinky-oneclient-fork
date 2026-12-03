#requires -Version 7.0
param([Parameter(Mandatory=$true)][string]$ToolBin)
$ErrorActionPreference='Stop'
 $sourceRoot=$PSScriptRoot
 $work=Join-Path $PSScriptRoot 'build'
if(!(Test-Path -LiteralPath (Join-Path $ToolBin 'clang-23.exe'))){throw 'LLVM-MinGW bin directory must contain clang-23.exe'}
$outputRoot=Join-Path $work 'native'
$objectRoot=Join-Path $outputRoot 'objects'
$importRoot=Join-Path $outputRoot 'imports'
New-Item -ItemType Directory -Path $outputRoot,$objectRoot,$importRoot -Force | Out-Null
$clang=Join-Path $toolBin 'clang-23.exe'
$dlltool=Join-Path $toolBin 'llvm-dlltool.exe'
$linker=Join-Path $toolBin 'ld.lld.exe'
foreach($dll in @('kernel32','user32','shell32','ucrtbase')){
 & $dlltool -m i386:x86-64 -d (Join-Path $sourceRoot "cmake\imports\$dll.def") -l (Join-Path $importRoot "$dll.lib")
 if($LASTEXITCODE -ne 0){throw 'Import generation failed'}
}
$inputs=@()
foreach($folder in @('src\engine','src\logic','src\platform')){
 $inputs+=Get-ChildItem -LiteralPath (Join-Path $sourceRoot $folder) -Recurse -File | Where-Object {$_.Extension -eq '.cpp' -or ($folder -eq 'src\logic' -and $_.Extension -eq '.h')} | ForEach-Object FullName
}
$inputs+=Join-Path $sourceRoot 'third_party\nanovg\src\nanovg.c'
$inputs+=Join-Path $sourceRoot 'src\platform\nanovg_impl.c'
$tasks=for($i=0;$i -lt $inputs.Count;$i++){[pscustomobject]@{Input=$inputs[$i];Output=(Join-Path $objectRoot ("source-$i.obj"))}}
$common=@('--driver-mode=cl','--target=x86_64-pc-windows-msvc','-c','-O2','-GS-','/Gy-',
 '-Xclang','-mframe-pointer=all','-Xclang','-target-feature','-Xclang','+slow-incdec',
 '-Xclang','-target-feature','-Xclang','-fast-11bytenop','-Xclang','-target-feature','-Xclang','-fast-15bytenop','-w',
 ('-I'+(Join-Path $sourceRoot 'include')),('-I'+(Join-Path $sourceRoot 'third_party\nanovg\src')),('-I'+(Join-Path $sourceRoot 'third_party\gl')),'-DAPIENTRY=')
Write-Output ("Compiling $($tasks.Count) original client sources with autosave changes...")
$tasks|ForEach-Object -Parallel {
 $ErrorActionPreference='Stop';$task=$_;$argsList=@($using:common)
 if([IO.Path]::GetExtension($task.Input) -eq '.h'){$argsList+='/TP'}
 if([IO.Path]::GetExtension($task.Input) -eq '.c'){$argsList+='-I'+(Join-Path $using:sourceRoot 'third_party\minicrt\include')}
 $firstLine=Get-Content -LiteralPath $task.Input -TotalCount 1
 if($firstLine -match '^// cflags:\s*(.+)$'){$argsList+=$Matches[1] -split '\s+'}
 $argsList+=$task.Input;$argsList+='-Fo'+$task.Output
 & $using:clang @argsList
 if($LASTEXITCODE -ne 0){throw ('Compilation failed: '+$task.Input)}
} -ThrottleLimit 8
$objects=@($tasks|ForEach-Object Output)
foreach($part in @('rdata','data','iat')){
 $object=Join-Path $objectRoot ("data-$part.obj")
 & $clang --target=x86_64-pc-windows-msvc -c (Join-Path $sourceRoot "src\data\$part.s") -o $object
 if($LASTEXITCODE -ne 0){throw 'Assembly failed'}
 $objects+=$object
}
$object=Join-Path $objectRoot 'chkstk.obj'
& $clang --target=x86_64-pc-windows-msvc -c (Join-Path $sourceRoot 'src\platform\win\chkstk.s') -o $object
if($LASTEXITCODE -ne 0){throw 'Stack probe assembly failed'}
$objects+=$object
$objects+=Get-ChildItem -LiteralPath $importRoot -Filter '*.lib'|ForEach-Object FullName
$response=Join-Path $outputRoot 'objects.rsp'
[IO.File]::WriteAllLines($response,($objects|ForEach-Object{'"'+$_+'"'}),[Text.UTF8Encoding]::new($false))
& $linker -flavor link /DLL ('/OUT:'+(Join-Path $outputRoot 'SlinkyNative.dll')) /NODEFAULTLIB /ENTRY:DllMain /SUBSYSTEM:WINDOWS /OPT:NOREF /OPT:NOICF /ERRORLIMIT:0 /MAP /MACHINE:X64 ('@'+$response)
if($LASTEXITCODE -ne 0){throw 'Native linking failed'}
Write-Output 'Autosave client DLL built.'
$payload=(Join-Path $outputRoot 'SlinkyNative.dll').Replace('\','/')
$resourceFile=Join-Path $outputRoot 'payload.rc'
$resourceObject=Join-Path $outputRoot 'payload.o'
[IO.File]::WriteAllText($resourceFile,('200 RCDATA "'+$payload+'"'),[Text.UTF8Encoding]::new($false))
& (Join-Path $ToolBin 'x86_64-w64-mingw32-windres.exe') -i $resourceFile -o $resourceObject
if($LASTEXITCODE -ne 0){throw 'Payload resource compilation failed'}
$injector=Join-Path $sourceRoot 'injector'
$exe=Join-Path $work 'Slinky.exe'
& (Join-Path $ToolBin 'x86_64-w64-mingw32-clang++.exe') -std=c++17 -O2 -D_WIN32_WINNT=0x0601 -static -static-libgcc -static-libstdc++ (Join-Path $injector 'main.cpp') (Join-Path $injector 'tui.cpp') (Join-Path $injector 'inject_windows.cpp') $resourceObject -lpsapi -lshell32 -ladvapi32 -o $exe
if($LASTEXITCODE -ne 0){throw 'Standalone executable build failed'}
Write-Output ('Built standalone executable: '+$exe)
