# Builds the desktop app with the C# compiler that is part of Windows.
param([string]$Out = "$PSScriptRoot\build\FPKEYAPP.EXE")
$ErrorActionPreference = 'Stop'
$net = "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319"
New-Item -ItemType Directory -Force (Split-Path $Out) | Out-Null
& "$net\csc.exe" /nologo /target:winexe /platform:anycpu /optimize+ /warn:4 /warnaserror+ /codepage:65001 "/out:$Out" "/win32manifest:$PSScriptRoot\app.manifest" `
  /r:System.dll /r:System.Core.dll /r:System.Drawing.dll /r:System.Windows.Forms.dll /r:Microsoft.CSharp.dll `
  "$PSScriptRoot\App.cs" "$PSScriptRoot\Setup.cs" "$PSScriptRoot\Device.cs" "$PSScriptRoot\Focus.cs"
if ($LASTEXITCODE) { exit $LASTEXITCODE }
"$Out  $((Get-Item $Out).Length) bytes"
