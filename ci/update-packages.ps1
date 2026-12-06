param (
    [Parameter(Mandatory)][string]$RepoName,
    [string]$OrgName,
    [bool]$DryRun = $false,
    # Where googletest's release tags are read, which the tests point at a
    # repository of their own.
    [string]$GoogleTestRepository = 'https://github.com/google/googletest'
)
$ErrorActionPreference = "Stop"
$PSNativeCommandUseErrorActionPreference = $true

# Called by common-ci's nightly package update, which opens a pull request
# when this changes a file. The one version this repository pins is
# googletest's, which CMakeLists.txt downloads by the commit of a release for
# the tests. This moves it to the commit of googletest's latest release, and
# the comment beside it to that release's tag. The tags are read with git, so
# no token or API limit is needed. The Visual Studio projects take googletest
# from a NuGet package of their own, which this leaves alone.

$cmakeLists = Join-Path (Resolve-Path $RepoName).Path 'CMakeLists.txt'
$pattern = '(?<before>FetchContent_Declare\(googletest URL https://github\.com/google/googletest/archive/)(?<commit>[0-9a-f]{40})(?<between>\.zip\) # )(?<tag>\S+)'
$text = [IO.File]::ReadAllText($cmakeLists)
$current = [regex]::Match($text, $pattern)
if (-not $current.Success) {
    throw "CMakeLists.txt no longer downloads googletest by a release's commit as this script expects, so it cannot be moved."
}

# Each release tag with the commit it names. A release is tagged vX.Y.Z, or
# release-X.Y.Z before 1.13. A prerelease such as v1.10.0-pre and a branch
# such as v1.10.x are not releases. An annotated tag is listed a second time with
# ^{} and the commit it points at, which is the one wanted.
$releases = @{}
foreach ($line in git ls-remote --tags $GoogleTestRepository) {
    $commit, $ref = $line -split "`t", 2
    if ($ref -match '^refs/tags/(?<tag>(v|release-)(?<version>\d+\.\d+\.\d+))(?<peeled>\^\{\})?$') {
        if ($Matches.peeled -or -not $releases.ContainsKey($Matches.tag)) {
            $releases[$Matches.tag] = @{ Tag = $Matches.tag; Version = [version]$Matches.version; Commit = $commit }
        }
    }
}
if ($releases.Count -eq 0) {
    throw "No release tags were found in $GoogleTestRepository."
}
$latest = $releases.Values | Sort-Object { $_.Version } | Select-Object -Last 1

if ($latest.Commit -eq $current.Groups['commit'].Value) {
    Write-Output "googletest is at its latest release, $($latest.Tag)."
    return
}
Write-Output "googletest moves from $($current.Groups['tag'].Value) to $($latest.Tag), $($latest.Commit)."
$text = $text.Substring(0, $current.Index) +
    $current.Groups['before'].Value + $latest.Commit + $current.Groups['between'].Value + $latest.Tag +
    $text.Substring($current.Index + $current.Length)
[IO.File]::WriteAllText($cmakeLists, $text)
