# Supply the clean editable project directory. Without -Build this only checks source and file paths.
[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)] [string] $ProjectDir,
    [switch] $Build,
    [string] $EngineRoot = $env:UE_ROOT,
    [string] $ArchiveDir,
    [ValidateRange(1,128)] [int] $Jobs = 4,
    [switch] $ConserveMemory,
    [switch] $IncludeExtraFiles
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$site = (Resolve-Path -LiteralPath $ProjectDir).Path
$project = Join-Path $site 'Qilan.uproject'
$issues = [System.Collections.Generic.List[string]]::new()
function Read-ProjectText([string] $RelativePath) {
    Get-Content -LiteralPath (Join-Path $site $RelativePath) -Encoding UTF8 -Raw
}
function Confirm-ProjectFile([string] $RelativePath) {
    $file = Join-Path $site $RelativePath
    if (!(Test-Path -LiteralPath $file -PathType Leaf) -or (Get-Item -LiteralPath $file).Length -eq 0) {
        $issues.Add("Missing or empty $RelativePath")
    }
}
function Confirm-ProjectToken {
    $cfg = Read-ProjectText 'Config/DefaultEngine.ini'
    if ($cfg -match '(?im)^\s*SecurityToken[ \t]*=[ \t]*\S') {
        $issues.Add('Config/DefaultEngine.ini contains an Android File Server credential. Remove before publication.')
    }
}
$descriptor = (Read-ProjectText 'Qilan.uproject') | ConvertFrom-Json
if ($descriptor.EngineAssociation -ne '5.9') { $issues.Add('The reference engine is UE 5.9.') }
$game = Read-ProjectText 'Config/DefaultGame.ini'
$engine = Read-ProjectText 'Config/DefaultEngine.ini'
Confirm-ProjectToken
foreach ($entry in @('GameDefaultMap=/Engine/Maps/Entry','EditorStartupMap=/Engine/Maps/Entry','GlobalDefaultGameMode=/Script/Qilan.QilanGameMode')) {
    if (!$engine.Contains($entry)) { $issues.Add("Expected map setting absent $entry") }
}
foreach ($entry in @('+MapsToCook=(FilePath="/Engine/Maps/Entry")','+DirectoriesToAlwaysCook=(Path="/Game/Qilan")','+DirectoriesToAlwaysCook=(Path="/Engine/EngineSky/VolumetricClouds")')) {
    if (!$game.Contains($entry)) { $issues.Add("Expected cook setting absent $entry") }
}
foreach ($folder in @('QilanData','RoomKit','RobotLife','Programs')) {
    if (!$game.Contains('+DirectoriesToAlwaysStageAsUFS=(Path="' + $folder + '")')) {
        $issues.Add("UFS directory missing $folder")
    }
}
if ((Read-ProjectText 'Source/Qilan/RobotLifeShows.inl').Contains('../Runs/')) {
    $issues.Add('Editor movie root still points outside the project.')
}
$ufs=[System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
foreach ($k in @('QilanData/world.json','QilanData/rigid.bin','QilanData/basins.bin','QilanData/cloth.bin',
                  'QilanData/fragments.bin','QilanData/meter.bin','QilanData/rainroof.bin','QilanData/score.bin',
                  'QilanData/FrontDoor/Journal.png','QilanData/FrontDoor/MirrorLife.png',
                  'RoomKit/desk.bin','RoomKit/ports.bin','RoomKit/salon.bin',
                  'RobotLife/fleet.json','RobotLife/flight.bin','RobotLife/hound.bin','RobotLife/kettle.bin',
                  'Programs/Aurum.rlv','Programs/Paws.rlv','Programs/Board.rlv','Programs/Aurum.wav','Programs/Paws.wav')) {
    [void]$ufs.Add($k)
}
$photoLine=[regex]::Match((Read-ProjectText 'Source/Qilan/MLType.inl'),'(?s)\bstopKeys\[\]\s*=\s*\{(.*?)\};').Groups[1].Value
$photoKeys=@([regex]::Matches($photoLine,'TEXT\("([A-Za-z0-9_]+)"\)') | ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique)
if ($photoKeys.Count -ne 26) { $issues.Add('Expected 26 unique directory photograph names.') }
foreach ($key in $photoKeys) { [void]$ufs.Add("QilanData/FrontDoor/Photos/$key.png") }
$actor = Read-ProjectText 'Source/Qilan/QilanR23.cpp'
$cast = Read-ProjectText 'Source/Qilan/QilanR23Cast.inl'
foreach ($match in [regex]::Matches($actor, '"(QilanData/[A-Za-z0-9_./-]+\.bin)"')) {
    [void]$ufs.Add($match.Groups[1].Value)
}
if (!$ufs.Contains('QilanData/QixueR23.bin') -or [regex]::Matches($cast, '(?m)^    \{[0-3], TEXT').Count -ne 26) {
    $issues.Add('Expected the R23 animation track and all 26 parts of the original character.')
}
foreach ($plugin in @('HairStrands','RigLogic','ACLPlugin','MetaHumanCharacter')) {
    if (!($descriptor.Plugins | Where-Object { $_.Name -eq $plugin -and $_.Enabled })) {
        $issues.Add("Missing character plugin $plugin")
    }
}
foreach ($key in $ufs) { Confirm-ProjectFile "Content/$key" }
foreach ($key in @('Source/Qilan.Target.cs','Source/QilanEditor.Target.cs','Source/Qilan/Qilan.Build.cs',
                   'Source/QilanEditor/QilanEditor.Build.cs','Content/Qilan/Masters/M_display.uasset',
                   'Content/Qilan/Meshes/SM_RL_Gate.uasset','Content/Qilan/Meshes/SM_RL_Board.uasset')) {
    Confirm-ProjectFile $key
}
if ($issues.Count) { throw ($issues -join [Environment]::NewLine) }
Write-Output ("Checked {0} UFS paths and the expected map and module settings." -f $ufs.Count)
# Only copy named notices. Do not ship a user's working tree or local changes by accident.
$repo = Split-Path -Parent $PSScriptRoot
$index = Get-Content -LiteralPath (Join-Path $PSScriptRoot 'unreal-assets.json') -Encoding UTF8 -Raw | ConvertFrom-Json
# Keep the complete cast, including indirect texture and animation references.
$character = @($index.packages | Where-Object { $_.id -ceq 'qixue-r23' })
if ($character.Count -ne 1) { throw 'Expected a single R23 character archive.' }
$assets = @($character[0].files | Where-Object { $_.path -match '^Content/(Qixue|Midnight)/.+\.uasset$' })
if ($assets.Count -ne 142) { throw 'Incomplete original character manifest.' }
$cookDirs = @([regex]::Matches($game, '\+DirectoriesToAlwaysCook=\(Path="/Game(/(?:Qixue|Midnight)/[^"]+)"\)') | ForEach-Object { $_.Groups[1].Value })
foreach ($item in $assets) {
    $directory = $item.path.Substring(7,$item.path.LastIndexOf('/')-7)
    if (!($cookDirs | Where-Object { $directory -ceq $_ -or $directory.StartsWith($_ + '/', [StringComparison]::Ordinal) })) {
        throw "Missing character cook directory $directory"
    }
    Confirm-ProjectFile $item.path
}
if ($issues.Count) { throw ($issues -join [Environment]::NewLine) }
# UE cooks these character directories and stages the four runtime data directories.
$known = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
foreach ($package in $index.packages) {
    foreach ($item in $package.files) { [void]$known.Add($item.path) }
}
$extras = @(
    foreach ($folder in @('QilanData','RoomKit','RobotLife','Programs','Qixue','Midnight')) {
        $root = Join-Path $site "Content/$folder"
        foreach ($file in Get-ChildItem -LiteralPath $root -Recurse -File -Force) {
            $relative = $file.FullName.Substring($site.TrimEnd('\').Length + 1).Replace('\','/')
            if (!$known.Contains($relative)) { $relative }
        }
    }
)
if ($extras.Count) {
    Write-Warning ("Additional UFS files that UE may include: " + ($extras -join ', '))
    if ($Build -and !$IncludeExtraFiles) {
        throw 'Review these files before packaging. Use -IncludeExtraFiles only for intended additions.'
    }
}
$notices = [ordered]@{}
foreach ($key in @('LICENSE','NOTICE')) {
    $notices[$key] = Join-Path $repo $key
}
foreach ($key in @('NOTICE.md','Licenses/Robot-Model-Notices.txt')) {
    $notices["Unreal/$key"] = Join-Path $repo "Unreal/$key"
}
foreach ($package in $index.packages) {
    foreach ($item in $package.files) {
        if (!$item.path.StartsWith('ThirdParty/')) { continue }
        if ($item.path -notmatch '^ThirdParty/[A-Za-z0-9_/-]+[A-Za-z0-9_.-]*$' -or $item.path.Contains('..')) {
            throw 'Unexpected notice path.'
        }
        $origin = Join-Path $site $item.path
        if ((Get-FileHash -Algorithm SHA256 -LiteralPath $origin).Hash -ne $item.sha256) {
            throw "Notice differs from manifest: $($item.path)"
        }
        $notices["Unreal/$($item.path)"] = $origin
    }
}
foreach ($origin in $notices.Values) {
    if (!(Test-Path -LiteralPath $origin -PathType Leaf)) { throw "Missing notice $origin" }
}
Write-Output ("Verified {0} project and asset notices." -f $notices.Count)
if (!$Build) { return }
if (!$EngineRoot -or !$ArchiveDir) { throw 'To build, supply -EngineRoot and a fresh -ArchiveDir.' }
$archive = [System.IO.Path]::GetFullPath($ArchiveDir)
if ((Test-Path -LiteralPath $archive) -or ($archive + '\').StartsWith(($site.TrimEnd('\') + '\'),[StringComparison]::OrdinalIgnoreCase)) {
    throw 'Choose a new archive directory outside the source tree.'
}
$tools = Join-Path (Resolve-Path -LiteralPath $EngineRoot).Path 'Engine/Build/BatchFiles'
$compile = Join-Path $tools 'Build.bat'
$uat = Join-Path $tools 'RunUAT.bat'
foreach ($tool in @($compile,$uat)) { if (!(Test-Path -LiteralPath $tool -PathType Leaf)) { throw "Missing $tool" } }
$ubt = @('-WaitMutex', "-MaxParallelActions=$Jobs")
$cooker = @()
if ($ConserveMemory) {
    $ubt += '-NoUBA'
    $cooker += '-AdditionalCookerOptions=-corelimit=4 -MaxWorkers=3 -asyncstaticmeshcompilation=0 -asynctexturecompilation=0 -asyncassetcompilationmaxconcurrency=2 -ini:Editor:[CookSettings]:MemoryMinFreeVirtual=7500,[CookSettings]:PackagesPerGC=182,[CookSettings]:MaxConcurrentShaderJobs=48 -ini:Engine:[ConsoleVariables]:Editor.AsyncAssetCompilationMaxMemoryUsage=3,[DevOptions.Shaders]:NumUnusedShaderCompilingThreads=3,[DevOptions.Shaders]:PercentageUnusedShaderCompilingThreads=82'
}
& $compile QilanEditor Win64 Development "-Project=$project" @ubt
if ($LASTEXITCODE) { throw "Editor build failed with exit code $LASTEXITCODE" }
& $uat BuildCookRun "-project=$project" -nop4 -platform=Win64 -clientconfig=Shipping -nocompileeditor -build -cook -map=/Engine/Maps/Entry -stage -pak -iostore -package -archive "-archivedirectory=$archive" -nodebuginfo -unattended -utf8output "-UbtArgs=$($ubt -join ' ')" @cooker
if ($LASTEXITCODE) { throw "BuildCookRun failed with exit code $LASTEXITCODE" }
Confirm-ProjectToken
if ($issues.Count) {throw ($issues -join [Environment]::NewLine)}
$containers=@(Get-ChildItem -LiteralPath $archive -Recurse -File -Filter '*.pak')
if (!$containers.Count) { throw 'The archive contains no .pak files.' }
$pak = Join-Path $EngineRoot 'Engine/Binaries/Win64/UnrealPak.exe'
$seen = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
foreach ($container in $containers) {
    $listing = & $pak $container.FullName -List
    if ($LASTEXITCODE) { throw "UnrealPak could not list $($container.Name)" }
    $flat = ($listing -join [Environment]::NewLine).Replace('\','/')
    foreach ($key in $ufs) {
        if ($flat.IndexOf($key,[StringComparison]::OrdinalIgnoreCase) -ge 0) { [void]$seen.Add($key) }
    }
}
$missing = @($ufs | Where-Object { !$seen.Contains($_) } | Sort-Object)
if ($missing.Count) { throw ('Expected UFS paths absent from archive listing. Inspect mount points and filters.' + [Environment]::NewLine + ($missing -join [Environment]::NewLine)) }
$windows = Join-Path $archive 'Windows'
if (!(Test-Path -LiteralPath (Join-Path $windows 'Qilan/Binaries/Win64/Qilan-Win64-Shipping.exe') -PathType Leaf)) {
    throw 'Cannot find the packaged Shipping binary.'
}
$credits = Join-Path $windows 'MirrorLife-Notices'
if (Test-Path -LiteralPath $credits) { throw 'Archive already contains project notices.' }
foreach ($key in $notices.Keys) {
    $file = Join-Path $credits $key
    [void][System.IO.Directory]::CreateDirectory([System.IO.Path]::GetDirectoryName($file))
    [System.IO.File]::Copy($notices[$key], $file, $false)
    if ((Get-FileHash -LiteralPath $file).Hash -ne (Get-FileHash -LiteralPath $notices[$key]).Hash) {
        throw "Notice copy failed: $key"
    }
}
Write-Output ("Archive contains the {0} expected UFS names and {1} notices. Test the packaged executable on a clean PC." -f $seen.Count,$notices.Count)

