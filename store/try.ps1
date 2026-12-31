# Signs a COPY with a throwaway test certificate, installs it, opens the app, takes a picture, and removes it again.
param([string]$Product)
$ErrorActionPreference = "Stop"
$id = Get-Content store/identity.json -Raw | ConvertFrom-Json
$bin = Get-ChildItem "C:\Program Files (x86)\Windows Kits\10\bin\10.*\x64\signtool.exe" | Sort-Object FullName | Select-Object -Last 1 | ForEach-Object DirectoryName
$cert = New-SelfSignedCertificate -Type Custom -Subject $id.publisher -KeyUsage DigitalSignature -FriendlyName test -CertStoreLocation Cert:\CurrentUser\My -TextExtension @("2.5.29.37={text}1.3.6.1.5.5.7.3.3", "2.5.29.19={text}")
Export-Certificate -Cert $cert -FilePath store/test.cer | Out-Null
Import-Certificate -FilePath store/test.cer -CertStoreLocation Cert:\LocalMachine\TrustedPeople | Out-Null
New-Item -ItemType Directory -Force store/shots, store/signed | Out-Null
Copy-Item "store/out/$Product.msix" store/signed
& "$bin\signtool.exe" sign /fd SHA256 /sha1 $cert.Thumbprint "store/signed/$Product.msix"; if ($LASTEXITCODE) { throw "signtool" }
Add-AppxPackage "store/signed/$Product.msix"
$pkg = Get-AppxPackage $id.$Product.name
Write-Host "installed: $($pkg.PackageFullName) in $($pkg.InstallLocation)"
if ($pkg.PackageFamilyName -ne $id.$Product.family) { throw "family name $($pkg.PackageFamilyName), Partner Center says $($id.$Product.family)" }
Write-Host "family name matches Partner Center: $($pkg.PackageFamilyName)"
Start-Process "shell:AppsFolder\$($pkg.PackageFamilyName)!App"
Start-Sleep 25
$p = Get-Process $Product -ErrorAction SilentlyContinue
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
$i = New-Object System.Drawing.Bitmap $b.Width, $b.Height
[System.Drawing.Graphics]::FromImage($i).CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size)
$i.Save("$PWD/store/shots/$Product.png")
if (-not $p) { Get-WinEvent -LogName Application -MaxEvents 15 | Format-List TimeCreated, ProviderName, Message; throw "$Product is not running" }
Write-Host "running: $($p.Path), window '$($p.MainWindowTitle)', $([int]($p.WorkingSet64 / 1MB)) MB"
Get-ChildItem "$env:LOCALAPPDATA\Packages\$($pkg.PackageFamilyName)\LocalCache" -Recurse -File -ErrorAction SilentlyContinue | ForEach-Object FullName
$p | Stop-Process
Remove-AppxPackage $pkg.PackageFullName
