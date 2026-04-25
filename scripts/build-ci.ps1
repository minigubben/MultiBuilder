param(
    [Parameter(Mandatory = $true)]
    [string]$WorkspaceRoot,

    [Parameter(Mandatory = $true)]
    [string]$RepoRoot,

    [Parameter(Mandatory = $true)]
    [string]$ModName,

    [Parameter(Mandatory = $true)]
    [string]$SmlVersion
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

function Assert-Command {
    param([Parameter(Mandatory = $true)][string]$Name)

    if (-not (Get-Command $Name -ErrorAction SilentlyContinue)) {
        throw "Required command '$Name' was not found on the runner PATH."
    }
}

function Invoke-Robocopy {
    param(
        [Parameter(Mandatory = $true)][string]$Source,
        [Parameter(Mandatory = $true)][string]$Destination,
        [string[]]$Options = @()
    )

    New-Item -ItemType Directory -Force -Path $Destination | Out-Null
    & robocopy $Source $Destination /MIR /NFL /NDL /NJH /NJS /NP @Options | Out-Null
    if ($LASTEXITCODE -gt 7) {
        throw "robocopy failed copying '$Source' to '$Destination' with exit code $LASTEXITCODE."
    }
}

function Invoke-Step {
    param(
        [Parameter(Mandatory = $true)][string]$FilePath,
        [Parameter(Mandatory = $true)][string[]]$Arguments,
        [string]$WorkingDirectory
    )

    if ($WorkingDirectory) {
        Push-Location $WorkingDirectory
    }

    try {
        & $FilePath @Arguments
        if ($LASTEXITCODE -ne 0) {
            throw "Command failed with exit code $LASTEXITCODE: $FilePath $($Arguments -join ' ')"
        }
    }
    finally {
        if ($WorkingDirectory) {
            Pop-Location
        }
    }
}

foreach ($command in 'git', 'gh', '7z') {
    Assert-Command -Name $command
}

foreach ($secretName in 'UE_GH_TOKEN', 'WWISE_B2_KEY_ID', 'WWISE_B2_KEY', 'WWISE_B2_BUCKET') {
    if ([string]::IsNullOrWhiteSpace((Get-Item "Env:$secretName").Value)) {
        throw "Missing required environment variable '$secretName'."
    }
}

$WorkspaceRoot = [System.IO.Path]::GetFullPath($WorkspaceRoot)
$RepoRoot = [System.IO.Path]::GetFullPath($RepoRoot)

$modSourceDir = Join-Path $RepoRoot "Mods\$ModName"
$pluginDescriptor = Join-Path $modSourceDir "$ModName.uplugin"
if (-not (Test-Path $pluginDescriptor)) {
    throw "Expected plugin descriptor at '$pluginDescriptor'."
}

if (Test-Path $WorkspaceRoot) {
    Remove-Item $WorkspaceRoot -Recurse -Force
}
New-Item -ItemType Directory -Force -Path $WorkspaceRoot | Out-Null

$smlRoot = Join-Path $WorkspaceRoot "SML"
$ueRoot = Join-Path $WorkspaceRoot "ue"
$artifactsDir = Join-Path $WorkspaceRoot "artifacts"
$uprojectPath = Join-Path $smlRoot "FactoryGame.uproject"
$buildBat = Join-Path $ueRoot "Engine\Build\BatchFiles\Build.bat"
$uatBat = Join-Path $ueRoot "Engine\Build\BatchFiles\RunUAT.bat"
$b2Exe = Join-Path $WorkspaceRoot "b2.exe"
$wwiseArchive = Join-Path $WorkspaceRoot "Wwise.7z"

Write-Host "Cloning SatisfactoryModLoader starter project tag v$SmlVersion"
Invoke-Step -FilePath "git" -Arguments @("clone", "--depth", "1", "--branch", "v$SmlVersion", "https://github.com/satisfactorymodding/SatisfactoryModLoader.git", $smlRoot)

Write-Host "Downloading Coffee Stain custom Unreal Editor"
New-Item -ItemType Directory -Force -Path $ueRoot | Out-Null
$env:GH_TOKEN = $env:UE_GH_TOKEN
Invoke-Step -FilePath "gh" -Arguments @("release", "download", "--repo", "satisfactorymodding/UnrealEngine", "-p", "UnrealEngine-CSS-Editor-Win64.7z.*") -WorkingDirectory $ueRoot
Invoke-Step -FilePath "7z" -Arguments @("x", "UnrealEngine-CSS-Editor-Win64.7z.001") -WorkingDirectory $ueRoot
Remove-Item (Join-Path $ueRoot "UnrealEngine-CSS-Editor-Win64.7z*") -Force
Invoke-Step -FilePath (Join-Path $ueRoot "SetupScripts\Register.bat") -Arguments @()

Write-Host "Downloading Wwise integration"
Invoke-Step -FilePath "powershell.exe" -Arguments @(
    "-NoLogo",
    "-NoProfile",
    "-ExecutionPolicy",
    "Bypass",
    "-Command",
    "Invoke-WebRequest -Uri 'https://github.com/Backblaze/B2_Command_Line_Tool/releases/download/v4.1.0/b2-windows.exe' -OutFile '$b2Exe'"
)
Invoke-Step -FilePath $b2Exe -Arguments @("account", "authorize", $env:WWISE_B2_KEY_ID, $env:WWISE_B2_KEY)
Invoke-Step -FilePath $b2Exe -Arguments @("file", "download", "b2://$($env:WWISE_B2_BUCKET)/Wwise.7z", $wwiseArchive)
Invoke-Step -FilePath "7z" -Arguments @("x", "-aoa", $wwiseArchive, "-o$($smlRoot)\Plugins\")
Remove-Item $wwiseArchive -Force
Remove-Item $b2Exe -Force

Write-Host "Copying mod into starter project"
Invoke-Robocopy -Source $modSourceDir -Destination (Join-Path $smlRoot "Mods\$ModName") -Options @("/XD", "Binaries", "Intermediate", "Saved")

if (-not (Test-Path $buildBat)) {
    throw "Build.bat not found at '$buildBat'."
}
if (-not (Test-Path $uatBat)) {
    throw "RunUAT.bat not found at '$uatBat'."
}
if (-not (Test-Path $uprojectPath)) {
    throw "FactoryGame.uproject not found at '$uprojectPath'."
}

Write-Host "Building Development Editor target"
Invoke-Step -FilePath $buildBat -Arguments @(
    "FactoryEditor",
    "Win64",
    "Development",
    "-project=$uprojectPath"
)

Write-Host "Packaging plugin with Alpakit automation"
Invoke-Step -FilePath $uatBat -Arguments @(
    "-ScriptsForProject=$uprojectPath",
    "PackagePlugin",
    "-Project=$uprojectPath",
    "-dlcname=$ModName",
    "-merge",
    "-build",
    "-server",
    "-clientconfig=Shipping",
    "-serverconfig=Shipping",
    "-platform=Win64",
    "-serverplatform=Win64+Linux",
    "-nocompileeditor",
    "-installed"
)

$archivedPluginsDir = Join-Path $smlRoot "Saved\ArchivedPlugins\$ModName"
if (-not (Test-Path $archivedPluginsDir)) {
    throw "Expected packaged output under '$archivedPluginsDir'."
}

New-Item -ItemType Directory -Force -Path $artifactsDir | Out-Null
Copy-Item (Join-Path $archivedPluginsDir "*.zip") -Destination $artifactsDir -Force

Write-Host "Packaged artifacts:"
Get-ChildItem $artifactsDir | Select-Object FullName, Length
