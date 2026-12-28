# Run once after installing Underlined.exe in its final location.
param([Parameter(Mandatory)][string]$Executable)

$ErrorActionPreference = 'Stop'
$app = Get-Item -LiteralPath $Executable
if ($app.Name -ne 'Underlined.exe' -or $app.PSIsContainer) {
    throw 'Expected a path to Underlined.exe'
}
$scheme = 'HKCU:\Software\Classes\underlined'
New-Item -Path $scheme -Force | Out-Null
Set-Item -Path $scheme -Value 'URL:Underlined'
New-ItemProperty -Path $scheme -Name 'URL Protocol' -Value '' -Force | Out-Null
New-Item -Path "$scheme\shell\open\command" -Force | Out-Null
Set-Item -Path "$scheme\shell\open\command" -Value ('"{0}" "%1"' -f $app.FullName)
