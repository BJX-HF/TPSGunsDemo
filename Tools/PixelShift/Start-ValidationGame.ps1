[CmdletBinding()]
param(
    [Parameter(Mandatory)][string] $WindowsRoot,
    [Parameter(Mandatory)][string[]] $ArgumentList,
    [switch] $Wait
)
$ErrorActionPreference='Stop'
$Root=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\..')).Path
if (Test-Path -LiteralPath (Join-Path $WindowsRoot 'TPSGunsDemo\Binaries\Win64\LyraGame-Win64-Shipping.exe')) {
    throw 'PixelPilot is only available in Development. Run Build.ps1 -Step Package -Configuration Development and use that stage for automation.'
}
# A standalone bundle already has a stable launcher and needs no project cache.
if (-not (Test-Path -LiteralPath (Join-Path $Root 'TPSGunsDemo.uproject'))) {
    $Launcher=Join-Path $WindowsRoot 'LyraGame.exe'
    return Start-Process -FilePath $Launcher -WorkingDirectory $WindowsRoot -ArgumentList $ArgumentList -WindowStyle Hidden -PassThru -Wait:$Wait
}

$Bin=(Resolve-Path -LiteralPath (Join-Path $WindowsRoot 'TPSGunsDemo\Binaries\Win64')).Path
$Run=Join-Path $Root 'Saved\PixelShift\ValidationBin'
$Game=Join-Path $Run 'LyraGame.exe'

# UE Trace listens even in unattended Development builds. Keep one executable
# path for the local inbound block rule. Never change firewall policy here.
# -BaseFromWorkingDir keeps cooked content, config and output in the chosen stage.
$Mutex=[Threading.Mutex]::new($false,'Local\TPSGunsDemo.PixelShift.ValidationBin')
try {
    try { $null=$Mutex.WaitOne() } catch [Threading.AbandonedMutexException] { }
    try {
        $Files=@(Get-Item -LiteralPath (Join-Path $Bin 'LyraGame.exe'))
        $Files+=Get-ChildItem -LiteralPath $Bin -File -Recurse -Filter '*.dll'
        foreach ($File in $Files) {
            $Dest=Join-Path $Run $File.FullName.Substring($Bin.Length+1)
            if ((Test-Path -LiteralPath $Dest -PathType Leaf) -and
                (Get-FileHash -LiteralPath $Dest).Hash -eq (Get-FileHash -LiteralPath $File.FullName).Hash) { continue }
            # Different builds cannot replace the runner while it is in use.
            Get-Process -Name LyraGame -ErrorAction SilentlyContinue |
                Where-Object { $_.Path -eq $Game } | Wait-Process
            [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($Dest)) | Out-Null
            Copy-Item -LiteralPath $File.FullName -Destination $Dest -Force
        }
        $Options=@('TPSGunsDemo','-BaseFromWorkingDir')+$ArgumentList
        $Process=Start-Process -FilePath $Game -WorkingDirectory $Bin -ArgumentList $Options -WindowStyle Hidden -PassThru
        # Retain the exit code even when Windows PowerShell waits after launch.
        $null=$Process.Handle
    }
    finally { $Mutex.ReleaseMutex() }
}
finally { $Mutex.Dispose() }
if ($Wait) { $Process.WaitForExit() }
return $Process
