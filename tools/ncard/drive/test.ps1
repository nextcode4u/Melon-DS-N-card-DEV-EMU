# Windows PowerShell, WinFsp. Exercise a generated virtual cart only.
param([Parameter(Mandatory)][string]$Exe, [Parameter(Mandatory)][string]$Payload)
$ErrorActionPreference='Stop'
$workspace=Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString())
[void][IO.Directory]::CreateDirectory($workspace)
function Invoke-ImageTool {
    $result=Start-Process -FilePath "$workspace\melonDS.exe" -WorkingDirectory $workspace -ArgumentList (@('--ncard-tool')+$args) -Wait -PassThru
    if($result.ExitCode -ne 0){throw "Image creation failed with $($result.ExitCode)"}
}
function Test-DriveMode([string]$kind) {
    $start=New-Object Diagnostics.ProcessStartInfo
    $start.FileName="$workspace\melonDS.exe"
    $start.WorkingDirectory=$workspace
    $start.UseShellExecute=$false
    $start.RedirectStandardInput=$true
    $start.RedirectStandardError=$true
    $start.CreateNoWindow=$true
    if ($kind -eq 'fault') {
        $start.EnvironmentVariables['MELONDS_NCARD_FAIL_PROGRAM']='1'
        $start.Arguments="--ncard-tool drive R rw virtual 0x2514f1ec fault.ncs"
    } else {
        $start.Arguments="--ncard-tool drive R $kind virtual 0x2514f1ec changes.ncs"
    }
    if ([IO.DriveInfo]::GetDrives().Name -contains 'R:\'){throw 'Test needs an unused R drive'}
    $p=[Diagnostics.Process]::Start($start)
    try {
      for($i=0;$i -lt 600 -and !$p.HasExited;$i++){
        if([IO.Directory]::Exists('R:\')){break}
        Start-Sleep -Milliseconds 100
      }
      if($p.HasExited -or ![IO.Directory]::Exists('R:\')){throw "Drive unavailable"}
      if([IO.DriveInfo]::new('R').VolumeLabel -ne 'NCard'){throw 'Unexpected volume'}
      $root=[IO.Directory]::GetFileSystemEntries('R:\')
      Write-Host "Root contains $($root.Count) items"
      if((Get-FileHash 'R:\xmenu.dat').Hash -ne (Get-FileHash 'xmenu.dat').Hash){throw 'menu mismatch'}
      $dir='R:\Drive QA'
      if($kind -eq 'fault'){
        $failed=$false
        try{[IO.File]::WriteAllText("R:\failure.txt","must fail")}catch{$failed=$true}
        if(!$failed -or !$p.WaitForExit(15000)){throw 'Drive did not stop on NAND fault'}
      }
      if($kind -eq 'rw'){
        [void][IO.Directory]::CreateDirectory($dir)
        [IO.File]::Copy("$workspace\xmenu.dat","$dir\Test data.bin")
        [IO.File]::Move("$dir\Test data.bin","$dir\Long file.bin")
        if((Get-FileHash "$dir\Long file.bin").Hash -ne (Get-FileHash 'xmenu.dat').Hash){throw 'copy mismatch'}
        [IO.File]::WriteAllText("$dir\ephemeral.txt",'Testing short files')
        [IO.File]::Delete("$dir\ephemeral.txt")
        [IO.File]::WriteAllText("$dir\check.txt",'Persisted')
        $name="Test-"+[char]0x65e5+[char]0x672c+" file.bin"
        $file=[IO.File]::Open("$dir\$name",[IO.FileMode]::CreateNew)
        try{
          $file.SetLength(8193)
          $file.Seek(8190,0) | Out-Null
          $file.Write([byte[]](3,4,5),0,3)
          $file.Flush($true)
          $p.StandardInput.Write("E");$p.StandardInput.Flush()
          Start-Sleep -Milliseconds 800
          if($p.HasExited){throw 'ejected while file open'}
        } finally {$file.Dispose()}
        $bytes=[IO.File]::ReadAllBytes("$dir\$name")
        if($bytes.Length -ne 8193 -or $bytes[8192] -ne 5 -or $bytes[100] -ne 0){throw 'seek failed'}
        [IO.File]::Delete("$dir\$name")
        $empty=[IO.Directory]::CreateDirectory("$dir\empty")
        [IO.Directory]::Delete($empty.FullName)
        [IO.File]::WriteAllText("$dir\check.txt",'Changed')
        [IO.File]::WriteAllText("$dir\check.txt",'Persisted')
        if([IO.File]::Exists("$dir\ephemeral.txt")){throw 'delete failed'}
        Write-Host 'PASS open file retained, Unicode, seek, resize, overwrite, directory removal'
      } elseif($kind -eq 'ro'){
        if([IO.File]::ReadAllText("$dir\check.txt") -ne 'Persisted'){throw 'reopen failure'}
        $denied=$false
        try{[IO.File]::WriteAllText("$dir\blocked.txt",'blocked')}catch{$denied=$true}
        if(!$denied){throw 'ro failed'}
      }
      Write-Host "PASS $kind"
    }finally{
      if(!$p.HasExited){
        Start-Sleep -Milliseconds 350
        $p.StandardInput.Write("E");$p.StandardInput.Flush()
        if(!$p.WaitForExit(10000)){ $p.StandardInput.Close(); throw "Eject failed" }
      }
      if(!$p.WaitForExit(15000)){throw "exit timed out"}
      Write-Host $p.StandardError.ReadToEnd()
      if($kind -eq 'fault'){
        if($p.ExitCode -eq 0){throw 'Drive returned success after fault'}
      } elseif($p.ExitCode -ne 0){throw "Drive worker exited with $($p.ExitCode)"}
    }
}
Copy-Item -LiteralPath $Exe -Destination "$workspace\melonDS.exe"
foreach ($filename in 'xmenu.dat','XuluDisk.nds'){
    Copy-Item -LiteralPath (Join-Path $Payload $filename) -Destination $workspace
}
Push-Location $workspace
try {
    Invoke-ImageTool image 128 128 32 fat fat.bin xmenu.dat
    Invoke-ImageTool image 128 128 32 fat.bin nand.bin
    Invoke-ImageTool install nand.bin 0x2514f1ec changes.ncs XuluDisk.nds readback.nds
    $base=(Get-FileHash 'nand.bin').Hash
    Test-DriveMode rw
    $journal=(Get-FileHash 'changes.ncs').Hash
    Test-DriveMode ro
    Copy-Item changes.ncs fault.ncs
    Test-DriveMode fault
    if($base -ne (Get-FileHash 'nand.bin').Hash -or $journal -ne (Get-FileHash 'changes.ncs').Hash){
        throw 'Unexpected modification'
    }
} finally {
    Pop-Location
}
# Remove only the disposable directory on success. Preserve failures for diagnosis.
[IO.Directory]::Delete($workspace,$true)
