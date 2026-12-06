# Packs and signs the three Xbox games as separate .appx files. Run from a VS
# developer prompt, which puts makeappx and signtool on PATH.
#
#   package.ps1 -BuildDir build -Out out [-Version 1.0.0.0]
#
# Writes to <Out>:
#   UFC3_<ver>_x64.appx  UFC3Reborn_<ver>_x64.appx  UFCForever_<ver>_x64.appx
#   UFC3MONS.cer                     (the signing certificate)
#   Microsoft.VCLibs.x64.14.00.appx  (the C++ runtime, installed once)

param(
    [Parameter(Mandatory = $true)] [string]$BuildDir,
    [Parameter(Mandatory = $true)] [string]$Out,
    [string]$Version = "1.0.0.0"
)

$ErrorActionPreference = "Stop"
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
New-Item -ItemType Directory -Force $Out | Out-Null

$games = @(
    @{ Exe = "ufc3.exe";       Folder = "ufc3";       File = "UFC3";
       Name = "UFC3MONS.Undisputed3";        Display = "UFC Undisputed 3";
       Desc = "UFC Undisputed 3. Game files in D:\DevelopmentFiles\UFC3" },
    @{ Exe = "ufc3reborn.exe"; Folder = "ufc3reborn"; File = "UFC3Reborn";
       Name = "UFC3MONS.Undisputed3Reborn";  Display = "UFC Undisputed 3 Reborn";
       Desc = "The Reborn mod. Game files in D:\DevelopmentFiles\UFC3Reborn" },
    @{ Exe = "ufcforever.exe"; Folder = "ufcforever"; File = "UFCForever";
       Name = "UFC3MONS.UndisputedForever";  Display = "UFC Undisputed Forever";
       Desc = "The Forever mod. Game files in D:\DevelopmentFiles\UFCForever" }
)

# One self-signed certificate for all three. Developer Mode installs any
# signed package whose signer matches the manifest's Publisher.
$cert = New-SelfSignedCertificate -Type Custom -Subject "CN=UFC3MONS" `
    -KeyUsage DigitalSignature -FriendlyName "UFC3MONS Xbox packages" `
    -CertStoreLocation "Cert:\CurrentUser\My" `
    -TextExtension @("2.5.29.37={text}1.3.6.1.5.5.7.3.3", "2.5.29.19={text}")
$tmp = if ($env:RUNNER_TEMP) { $env:RUNNER_TEMP } else { $env:TEMP }
$pfx = Join-Path $tmp "ufc3mons.pfx"
$pw = ConvertTo-SecureString -String "ufc3mons" -Force -AsPlainText
Export-PfxCertificate -Cert $cert -FilePath $pfx -Password $pw | Out-Null
Export-Certificate -Cert $cert -FilePath (Join-Path $Out "UFC3MONS.cer") | Out-Null

$template = Get-Content (Join-Path $here "AppxManifest.xml.in") -Raw
foreach ($g in $games) {
    $layout = Join-Path $Out ("layout-" + $g.Folder)
    if (Test-Path $layout) { Remove-Item $layout -Recurse -Force }
    New-Item -ItemType Directory -Force $layout | Out-Null

    Copy-Item (Join-Path $BuildDir $g.Exe) (Join-Path $layout $g.Exe)
    Copy-Item -Recurse (Join-Path $here ("titles\" + $g.Folder + "\Assets")) (Join-Path $layout "Assets")
    $manifest = $template.Replace("@NAME@", $g.Name).Replace("@DISPLAY@", $g.Display).
        Replace("@DESC@", $g.Desc).Replace("@EXE@", $g.Exe).Replace("@VERSION@", $Version)
    Set-Content (Join-Path $layout "AppxManifest.xml") $manifest -Encoding UTF8

    $appx = Join-Path $Out ("{0}_{1}_x64.appx" -f $g.File, $Version)
    & makeappx pack /o /d $layout /p $appx
    if ($LASTEXITCODE -ne 0) { throw "makeappx failed for $($g.File) ($LASTEXITCODE)" }
    & signtool sign /fd SHA256 /f $pfx /p ufc3mons $appx
    if ($LASTEXITCODE -ne 0) { throw "signtool failed for $($g.File) ($LASTEXITCODE)" }
    Remove-Item $layout -Recurse -Force
}

# The C++ runtime the games depend on. The console needs it installed once.
$vclibs = Get-ChildItem "${env:ProgramFiles(x86)}\Microsoft SDKs\Windows Kits\10\ExtensionSDKs\Microsoft.VCLibs" `
    -Recurse -Filter "Microsoft.VCLibs.x64.14.00.appx" -ErrorAction SilentlyContinue |
    Where-Object { $_.FullName -match "\\Retail\\" } | Select-Object -First 1
if ($vclibs) {
    Copy-Item $vclibs.FullName $Out
} else {
    Write-Warning "Microsoft.VCLibs.x64.14.00.appx not found on this machine"
}

Get-ChildItem $Out | Select-Object Name, Length
