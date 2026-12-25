param([Parameter(Mandatory=$true)][string]$ManagerExe)
$ErrorActionPreference='Stop'
if((Get-FileHash -LiteralPath $ManagerExe).Hash -ne '3278EF95B0326B9129455CB4C1E8F93FE7092CD8FCDD307E89134FFF909D6385'){throw 'Expected original 3.2.5 Manager'}
$a=[Reflection.Assembly]::LoadFile((Resolve-Path -LiteralPath $ManagerExe).Path)
$s=$a.GetManifestResourceStream('Content.bin')
$f=[IO.File]::Create("$PSScriptRoot/Manager/Content.bin")
try{$s.CopyTo($f)}finally{$f.Dispose();$s.Dispose()}
