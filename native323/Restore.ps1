param([Parameter(Mandatory=$true)][string]$ManagerExe)
$ErrorActionPreference='Stop'
if((Get-FileHash -LiteralPath $ManagerExe).Hash -ne '89BC7EC2C21397BBD318EE725DB7AB240D2B4B8BE43058C7BDCD88CF3920F712'){throw 'Expected original 3.2.3 Manager'}
$a=[Reflection.Assembly]::LoadFile((Resolve-Path -LiteralPath $ManagerExe).Path)
$s=$a.GetManifestResourceStream('Content.bin')
$f=[IO.File]::Create("$PSScriptRoot/Manager/Content.bin")
try{$s.CopyTo($f)}finally{$f.Dispose();$s.Dispose()}
