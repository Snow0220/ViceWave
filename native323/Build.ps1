param([switch]$Test)
$ErrorActionPreference='Stop'
Push-Location "$PSScriptRoot/Manager"
try{
 $fw="$env:WINDIR/Microsoft.NET/Framework64/v4.0.30319"
 $args32=@('/nologo','/codepage:65001','/optimize+','/platform:x64',"/r:$fw/System.Web.Extensions.dll","/r:$fw/System.Xaml.dll","/r:$fw/WPF/PresentationFramework.dll","/r:$fw/WPF/PresentationCore.dll","/r:$fw/WPF/WindowsBase.dll",'/resource:banner.png,banner.png','/resource:Shell.xaml,Shell.xaml','/resource:Index.txt,Index.txt','/resource:Content.bin,Content.bin','/resource:Retired.txt,Retired.txt','/resource:publisher.public,publisher.xml')
 if($Test){$args32+=@('/target:exe','/main:Manager','/define:VWQA','/out:../QA32.exe')}else{$args32+=@('/target:winexe','/out:../ViceWave.Manager.exe')}
 & "$fw/csc.exe" @args32 *.cs
 if($LASTEXITCODE){throw 'Manager build failed'}
}finally{Pop-Location}
