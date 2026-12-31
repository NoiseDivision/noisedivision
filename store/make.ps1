# Makes store/out/<PRODUCT>.msix from art/<PRODUCT>.exe (and art/Models for DECANT). Unsigned: the Store signs it.
param([string]$Product, [string]$Description)
$ErrorActionPreference = "Stop"
$id = Get-Content store/identity.json -Raw | ConvertFrom-Json
$v = [regex]::Match((Get-Content "plugins/$Product/CMakeLists.txt" -Raw), "project\($Product VERSION ([\d.]+)\)").Groups[1].Value
$bin = Get-ChildItem "C:\Program Files (x86)\Windows Kits\10\bin\10.*\x64\makeappx.exe" | Sort-Object FullName | Select-Object -Last 1 | ForEach-Object DirectoryName
$dir = "store/stage/$Product"; New-Item -ItemType Directory -Force $dir, store/out | Out-Null
Copy-Item "art/$Product.exe" $dir; Copy-Item -Recurse "store/$Product/Assets" $dir
Copy-Item LICENSE "$dir/LICENSE.txt"; Copy-Item NOTICE.md "$dir/NOTICE.txt"
if ($Product -eq "DECANT") { Copy-Item -Recurse art/Models "$dir/Models" }
$m = Get-Content store/AppxManifest.xml -Raw
$map = @{ NAME = $id.$Product.name; PUBLISHER = $id.publisher; PUBLISHERNAME = $id.publisherDisplayName; VERSION = "$v.0"; TITLE = $id.$Product.title; PRODUCT = $Product; DESCRIPTION = $Description }
foreach ($k in $map.Keys) { $m = $m.Replace("{$k}", [System.Security.SecurityElement]::Escape($map[$k])) }
[IO.File]::WriteAllText("$PWD/$dir/AppxManifest.xml", $m)
# the index of the icon sizes
Push-Location $dir
& "$bin\makepri.exe" createconfig /cf ../priconfig.xml /dq en-US /o; if ($LASTEXITCODE) { throw "makepri createconfig" }
& "$bin\makepri.exe" new /pr . /cf ../priconfig.xml /of resources.pri /o; if ($LASTEXITCODE) { throw "makepri new" }
Pop-Location
& "$bin\makeappx.exe" pack /d $dir /p "store/out/$Product.msix" /o; if ($LASTEXITCODE) { throw "makeappx" }
Get-Item "store/out/$Product.msix" | Select-Object Name, Length
