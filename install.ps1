# Puts Blood File Explorer in your own programs folder and adds it to the Start menu and desktop.
# Needs no administrator rights. Run it again to update. To remove it: install.ps1 -Remove
param([switch]$Remove)
$ErrorActionPreference = 'Stop'
$name = 'Blood File Explorer'
$to = Join-Path $env:LOCALAPPDATA "Programs\$name"
$exe = Join-Path $to "$name.exe"
$links = @((Join-Path ([Environment]::GetFolderPath('Programs')) "$name.lnk"), (Join-Path ([Environment]::GetFolderPath('Desktop')) "$name.lnk"))

if ($Remove) {
    foreach ($f in $links + $exe) { if (Test-Path -LiteralPath $f) { Remove-Item -LiteralPath $f } }
    Write-Output "Removed $name. Your settings are still in $env:APPDATA\$name."
    return
}

New-Item -ItemType Directory -Force $to | Out-Null
Copy-Item -LiteralPath (Join-Path $PSScriptRoot "$name.exe") -Destination $exe -Force
$shell = New-Object -ComObject WScript.Shell
foreach ($f in $links) {
    $l = $shell.CreateShortcut($f)
    $l.TargetPath = $exe
    $l.WorkingDirectory = $to
    $l.Description = 'A small, fast file manager'
    $l.Save()
}
Write-Output "Installed: $exe"
foreach ($f in $links) { Write-Output "Shortcut:  $f  $(Test-Path -LiteralPath $f)" }
Start-Process -FilePath $exe
