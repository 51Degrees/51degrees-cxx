# The checks that .github/workflows/check-pull-request.yml runs on every pull
# request, whichever files it changes.
#
# Every test file has to be in its Visual Studio project, which lists its files
# by name.

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true

& "$PSScriptRoot/check-visual-studio-tests.ps1" -RepoPath (Split-Path $PSScriptRoot)
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
