param([Parameter(Mandatory=$true)][string]$ManagerExe)
$ErrorActionPreference='Stop'
if((Get-FileHash -LiteralPath $ManagerExe).Hash -ne 'F7DC51F36849960DF742783CD96F3361BADE791034EDEC1C522617872810E4FB'){throw 'Expected original 3.2.4 Manager'}
$a=[Reflection.Assembly]::LoadFile((Resolve-Path -LiteralPath $ManagerExe).Path)
$s=$a.GetManifestResourceStream('Content.bin')
$f=[IO.File]::Create("$PSScriptRoot/Manager/Content.bin")
try{$s.CopyTo($f)}finally{$f.Dispose();$s.Dispose()}
