# Each test makes a stand-in for googletest's repository with release tags
# and a repository whose CMakeLists.txt downloads googletest by a commit,
# then runs the script as common-ci does, from the folder above it.
BeforeAll {
    $script:Script = Join-Path $PSScriptRoot 'update-packages.ps1'

    function New-GitRepository([string]$Path) {
        New-Item -ItemType Directory $Path | Out-Null
        git -C $Path init --quiet
        git -C $Path config user.name 'Test'
        git -C $Path config user.email 'test@example.com'
        git -C $Path config commit.gpgsign false
    }

    # googletest with release-1.12.1 as a plain tag, v1.14.0 as an annotated
    # tag and v1.9.0, each on its own commit, so the commit of each is known.
    # The two later tags have googletest's shapes for a prerelease and for a
    # branch, and are not releases.
    $script:GoogleTest = Join-Path $TestDrive 'googletest'
    New-GitRepository $GoogleTest
    $script:Commits = @{}
    foreach ($tag in 'v1.9.0', 'release-1.12.1', 'v1.14.0', 'v1.15.0-pre', 'v1.16.x') {
        git -C $GoogleTest commit --quiet --allow-empty -m $tag
        $Commits[$tag] = git -C $GoogleTest rev-parse HEAD
        if ($tag -eq 'v1.14.0') {
            git -C $GoogleTest tag -a -m $tag $tag
        } else {
            git -C $GoogleTest tag $tag
        }
    }

    function New-Repository([string]$Tag) {
        $path = Join-Path $TestDrive "repository-$([Guid]::NewGuid())"
        New-GitRepository $path
        $line = "`tFetchContent_Declare(googletest URL https://github.com/google/googletest/archive/$($Commits[$Tag]).zip) # $Tag"
        Set-Content (Join-Path $path 'CMakeLists.txt') @('if (BUILD_TESTING)', $line, 'endif()')
        git -C $path add -A
        git -C $path commit --quiet -m 'First'
        return $path
    }

    function Invoke-Script([string]$Path) {
        Push-Location (Split-Path $Path)
        try {
            & $Script -RepoName (Split-Path -Leaf $Path) -OrgName '51degrees' -DryRun $true `
                -GoogleTestRepository $GoogleTest
        } finally {
            Pop-Location
        }
    }
}

# git writes its objects read-only on Windows, and Pester can't delete those
# when it removes TestDrive, so the repositories are removed here first.
AfterAll {
    Get-ChildItem $TestDrive -Directory | Remove-Item -Recurse -Force
}

Describe 'update-packages.ps1' {

    It 'moves googletest to the commit of its latest release, annotated or not, and names it' {
        $repo = New-Repository 'release-1.12.1'
        $output = Invoke-Script $repo
        $output | Should -Match 'from release-1\.12\.1 to v1\.14\.0'
        $text = Get-Content -Raw (Join-Path $repo 'CMakeLists.txt')
        $text | Should -Match "archive/$($Commits['v1.14.0'])\.zip\) # v1\.14\.0"
        $diff = @(git -C $repo diff -U0 | Where-Object { $_ -match '^[-+]\s' })
        $diff.Count | Should -Be 2
    }

    It 'leaves out a prerelease and a branch tag' {
        $repo = New-Repository 'v1.9.0'
        Invoke-Script $repo | Out-Null
        Get-Content -Raw (Join-Path $repo 'CMakeLists.txt') | Should -Match '# v1\.14\.0'
    }

    It 'changes nothing when googletest is at its latest release' {
        $repo = New-Repository 'v1.14.0'
        Invoke-Script $repo | Should -Match 'at its latest release, v1\.14\.0'
        git -C $repo status --porcelain | Should -BeNullOrEmpty
    }

    It 'fails, naming the reason, when CMakeLists.txt no longer downloads googletest that way' {
        $repo = New-Repository 'v1.14.0'
        Set-Content (Join-Path $repo 'CMakeLists.txt') 'find_package(GTest)'
        { Invoke-Script $repo } | Should -Throw '*no longer downloads googletest*'
    }

    It 'matches the line CMakeLists.txt has now' {
        $text = Get-Content -Raw (Join-Path $PSScriptRoot '..' 'CMakeLists.txt')
        $text | Should -Match 'FetchContent_Declare\(googletest URL https://github\.com/google/googletest/archive/[0-9a-f]{40}\.zip\) # \S+'
    }
}
