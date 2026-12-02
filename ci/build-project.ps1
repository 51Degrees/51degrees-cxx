param(
    [Parameter(Mandatory)][string]$RepoName,
    [string]$Name = "Release_x64",
    [string]$Arch = "x64",
    [string]$Configuration = "Release",
    [string]$BuildMethod = "cmake",
    [string[]]$Products,
    [bool]$IpiSymbols = $true,
    [bool]$CxxBothProducts,
    # Also installs the libraries and builds test/install against them.
    [bool]$InstallCheck,
    [bool]$ExceptionsDisabled,
    # Builds the libraries, examples and tools without the tests.
    [bool]$BuildOnly,
    [bool]$Asan,
    # The branch a pull request merges into, which its changes are measured
    # against.
    [string]$Branch = 'main'
)
$ErrorActionPreference = "Stop"
. $PSScriptRoot/products.ps1

# A warning fails every CMake build this script runs, check-install.ps1's
# included, as the default of the CMake option of the same name.
$env:_51DEGREES_WARNINGS_AS_ERRORS = 'true'

$Products = Get-Products -Products $Products -RepoPath $RepoName -Branch $Branch
if (!$Products) {
    Write-Output "Nothing in '$Name' is affected by this change"
    exit 0
}

function OnOff([bool]$value) { $value ? 'ON' : 'OFF' }

if ($BuildMethod -eq "cmake") {

    # One configure builds every product in the entry. The large data file
    # copy of the common tests runs on 64 bit only. cxx/build-project.ps1 selects
    # 32 bit on Windows, and Linux needs the CMake option.
    $extraArgs = @(
        "-D_51DEGREES_32BIT=$(OnOff ($IsLinux -and $Arch -eq 'x86'))"
        "-D_51DEGREES_BUILD_DEVICE_DETECTION=$(OnOff ($Products -contains 'dd'))"
        "-D_51DEGREES_BUILD_IP_INTELLIGENCE=$(OnOff ($Products -contains 'ipi'))"
        "-D_51DEGREES_COMMON_CXX_BUILD_TESTING=$(OnOff ($Products -contains 'common'))"
        "-D_51DEGREES_COMMON_CXX_BUILD_TESTING_IPI=$(OnOff ($Arch -in 'x64', 'arm64'))"
        "-D_51DEGREES_IPI_SYMBOLS=$(OnOff $IpiSymbols)"
        "-D_51DEGREES_CXX_BOTH_PRODUCTS=$(OnOff $CxxBothProducts)"
        "-D_51DEGREES_WITH_ASAN=$(OnOff $Asan)"
        # Every AddressSanitizer build also checks for undefined behaviour.
        "-D_51DEGREES_WITH_UBSAN=$(OnOff $Asan)"
    )
    # The tests read the exception that ExceptionsDisabled removes, so the
    # entry that turns it on is BuildOnly as well.
    if ($ExceptionsDisabled) { $extraArgs += "-D_51DEGREES_EXCEPTIONS_DISABLED=ON" }
    if ($BuildOnly) { $extraArgs += "-DBUILD_TESTING=OFF" }
    & $PSScriptRoot/cxx/build-project.ps1 -RepoName $RepoName -ProjectDir . -Name $Name `
        -Configuration $Configuration -Arch $Arch -BuildMethod $BuildMethod `
        -ExtraArgs $extraArgs

    # CMake builds both copies of common in these cases.
    if ($IpiSymbols -and ($Products -contains 'ipi' -or
        ($Products -contains 'common' -and $Arch -in 'x64', 'arm64'))) {
        & $PSScriptRoot/check-common-symbols.ps1 -BuildPath "$RepoName/build" `
            -Cxx:$CxxBothProducts
    }

    if ($InstallCheck) {
        & $PSScriptRoot/check-install.ps1 -RepoName $RepoName -Arch $Arch `
            -Configuration $Configuration -Products $Products -Options $extraArgs
    }

} elseif ($BuildMethod -eq "msbuild") {

    # The test projects list their files by name, so check none is missing.
    & $PSScriptRoot/check-visual-studio-tests.ps1 -RepoPath $RepoName
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

    foreach ($product in $Products) {
        if (!$SolutionDirs.ContainsKey($product)) {
            Write-Output "No Visual Studio build for '$product'"
            continue
        }
        & $PSScriptRoot/cxx/build-project.ps1 -RepoName $RepoName -ProjectDir $SolutionDirs[$product] `
            -Name "$Name-$product" -Configuration $Configuration -Arch $Arch `
            -BuildMethod $BuildMethod
    }

    # Common is also built with large data file support, x64 release only.
    if ($Products -contains 'common' -and $Arch -eq "x64" -and
        !$Configuration.StartsWith("Debug")) {
        & $PSScriptRoot/cxx/build-project.ps1 -RepoName $RepoName -ProjectDir $SolutionDirs.common `
            -Name "${Name}_LargeDataFiles" -BuildDir "build-LargeDataFiles" `
            -Configuration "$Configuration-LargeDataFiles" -Arch $Arch `
            -BuildMethod $BuildMethod
    }

} else {
    Write-Error "The build method '$BuildMethod' is not supported."
}

exit $LASTEXITCODE
