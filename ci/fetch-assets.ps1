param (
    # The products to fetch for, every product when not given.
    [string[]]$Products,
    # A build only entry runs nothing, so it needs no data files.
    [bool]$BuildOnly,
    # The standard set of a pull request runs no IP Intelligence test, so it
    # needs no IP Intelligence data file.
    [string]$Depth
)
$ErrorActionPreference = "Stop"
. $PSScriptRoot/products.ps1

if ($BuildOnly) {
    Write-Output "No data files are needed to build without tests"
    exit 0
}

$Products = $Products ? $Products : $AllProducts
$data = "$PSScriptRoot/../data"

# Every data file the tests read is an asset in ./assets. In GitHub Actions
# common-ci restores them from its one shared copy, which its Nightly Shared
# Assets workflow downloads each day, and no other job downloads a data file.
# Elsewhere common-ci's steps/fetch-assets.ps1 downloads a missing one, the
# licensed files with the license key in _51DEGREES_LICENSE_KEY.

# Points an example's data file variable at a file this script has put in
# place, so that no example downloads a data file in CI. It's set in this
# process for the scripts that run after this one in the same step, and in
# GITHUB_ENV for the steps after it.
function Set-DataFilePath([string]$Name, [string]$Path) {
    $fullPath = (Resolve-Path $Path).Path
    Set-Item "env:$Name" $fullPath
    if ($env:GITHUB_ENV) {
        Add-Content $env:GITHUB_ENV "$Name=$fullPath"
    }
    Write-Output "$Name is $fullPath"
}

if ($Products -contains 'dd') {
    $deviceDetectionData = "$data/device-detection"

    ./steps/fetch-assets.ps1 -Assets "TAC-HashV41.hash", "51Degrees-LiteV4.1.hash", "20000 Evidence Records.yml"

    Copy-Item "assets/TAC-HashV41.hash" $deviceDetectionData
    Copy-Item "assets/51Degrees-LiteV4.1.hash" $deviceDetectionData
    Copy-Item "assets/20000 Evidence Records.yml" $deviceDetectionData

    # The examples name the Lite file, so they get the same file as before.
    Set-DataFilePath '_51DEGREES_DD_PATH' "$deviceDetectionData/51Degrees-LiteV4.1.hash"
}

if ($Products -contains 'ipi' -and $Depth -ne 'standard') {
    $ipIntelligenceData = "$data/ip-intelligence"

    ./steps/fetch-assets.ps1 -Assets '51Degrees-EnterpriseIpiV41.ipi', '51Degrees-LiteIpiV41.ipi', '51Degrees-IPIV4AsnIpiV41.ipi'
    # The shared copy names the Lite file 51Degrees-LiteIpiV41.ipi, and the
    # tests and examples use the name the data repository unpacks it to, as
    # in the other repositories. Off Windows, the tests that hold two copies
    # of the data load the Lite file, because two copies of the Enterprise
    # file need more memory than a 16 GB runner has.
    New-Item -ItemType SymbolicLink -Force -Target "$PWD/assets/51Degrees-LiteIpiV41.ipi" -Path "$ipIntelligenceData/51Degrees-LiteV41.ipi"
    New-Item -ItemType SymbolicLink -Force -Target "$PWD/assets/51Degrees-EnterpriseIpiV41.ipi" -Path "$ipIntelligenceData/51Degrees-EnterpriseIpiV41.ipi"
    Copy-Item "assets/51Degrees-IPIV4AsnIpiV41.ipi" $ipIntelligenceData

    # The examples read the Enterprise file through this variable.
    Set-DataFilePath '_51DEGREES_IPI_PATH' "$ipIntelligenceData/51Degrees-EnterpriseIpiV41.ipi"

    Write-Host "Assets: $(@(Get-ChildItem assets).Count) files"

    Push-Location $ipIntelligenceData
    try {
        ./evidence-gen.ps1 -v4 10000 -v6 10000
    } finally {
        Pop-Location
    }
}
