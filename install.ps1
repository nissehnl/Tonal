# Installs the built Tonal.vst3 into the system VST3 folder (requires administrator rights).
$src = Join-Path $PSScriptRoot "build\Tonal_artefacts\Release\VST3\Tonal.vst3"
$dst = "C:\Program Files\Common Files\VST3\Tonal.vst3"
if (Test-Path $dst) { Remove-Item $dst -Recurse -Force }
Copy-Item $src $dst -Recurse -Force
Write-Host "Installed to $dst"
