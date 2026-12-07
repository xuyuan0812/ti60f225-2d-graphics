param([string]$Python='python')
$ErrorActionPreference='Stop'
& $Python (Join-Path $PSScriptRoot 'build_app.py')
if ($LASTEXITCODE -ne 0) { throw 'Application build failed' }
