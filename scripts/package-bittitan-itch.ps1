# Stage the built Windows client and a separate dedicated server. No upload.
param([ValidatePattern('^\d+\.\d+\.\d+(?:\.\d+)?$')][string]$Version='0.23.1',
      [ValidatePattern('^[A-Za-z0-9_-]{43}$')][string]$ProductionFingerprint=$env:BITTITAN_PRODUCTION_FINGERPRINT,
      [ValidatePattern('^[a-z][a-z0-9-]{0,23}$')][string]$BuildLabel,
      [ValidatePattern('^bittitan(?:_[a-z0-9_]+)?\.exe$')][string]$ClientExe='bittitan.exe')
$ErrorActionPreference='Stop'
$root=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$build=Join-Path $root 'build/windows-release'
$release=Join-Path $build 'Release'
$manifest = Get-Content -LiteralPath (Join-Path $build 'birch-build-Release.json') -Raw | ConvertFrom-Json
if ($manifest.scope -notin @('bt', 'active')) {
    throw 'Wrong build scope. Run scripts/build.py --scope bt before packaging.'
}
$cmake=Join-Path $root '.tools/python/cmake/data/bin/cmake.exe'
if (!(Test-Path -LiteralPath $cmake)) { $cmake=(Get-Command cmake).Source }
$name="BitTitan-$Version-windows-x64"
if ($BuildLabel) { $name+="-$BuildLabel" }
$client=Join-Path $root "artifacts/itch/$name"
$server=Join-Path $root "artifacts/bittitan-server/$name-server"
foreach ($dir in @($client,$server)) {
    foreach ($item in @($dir,"$dir.zip","$dir.zip.sha256")) {
        if (Test-Path -LiteralPath $item) { throw "Already exists. Use another -BuildLabel to keep $item." }
    }
}
foreach ($exe in @('bittitan.exe','bittitan_host.exe','bittitan_accounts.exe')) {
    $expected=if ($exe -eq 'bittitan.exe') { "Bit Titans $Version" } else { $Version }
    $source=if ($exe -eq 'bittitan.exe') { $ClientExe } else { $exe }
    if ($exe -ne 'bittitan.exe') {
        $game=& (Join-Path $release $source) --game-id
        if ($LASTEXITCODE -or "$game" -cne 'bittitan') { throw "Wrong game identity for $exe." }
    }
    $actual=& (Join-Path $release $source) --version
    if ($LASTEXITCODE -or "$actual" -cne $expected) { throw "Rebuild $exe for $Version." }
}
$settings='bittitan-multiplayer.json'
$config=Get-Content -Raw -LiteralPath (Join-Path $release $settings) | ConvertFrom-Json
if ((($config.PSObject.Properties.Name | Sort-Object) -join ',') -cne 'address,client_id,fingerprint' -or
    $config.address -cne 'bit-titans.squadserver.net:38121' -or
    $config.client_id -cne '1583534967881736416' -or
    $config.fingerprint -cnotmatch '^[A-Za-z0-9_-]{43}$') { throw 'Unexpected public server settings.' }
if (!$ProductionFingerprint -or $config.fingerprint -cne $ProductionFingerprint) {
    throw 'Supply -ProductionFingerprint from the verified production server. Refusing unverified settings.'
}

& $cmake --install $build --config Release --component BitTitan --prefix $client
if ($LASTEXITCODE) { throw 'Client install failed.' }
# Allow a separately linked client when the regular executable is in use.
if ($ClientExe -ne 'bittitan.exe') {
    Copy-Item -LiteralPath (Join-Path $release $ClientExe) -Destination (Join-Path $client 'bittitan.exe') -Force
}
& $cmake --install $build --config Release --component BitTitanHost --prefix $server
if ($LASTEXITCODE) { throw 'Host install failed.' }
$utf8=[Text.UTF8Encoding]::new($false)
$manifest=@('[[actions]]','name = "play"','path = "bittitan.exe"','platform = "windows"','','[[prereqs]]','name = "vcredist-v14-x64"','')
[IO.File]::WriteAllLines((Join-Path $client '.itch.toml'),$manifest,$utf8)
$launcher=@(
    '@echo off',
    'setlocal',
    'set "FEATURED_ARGS="',
    'if defined BITTITAN_FEATURED set "FEATURED_ARGS=--featured %BITTITAN_FEATURED%"',
    '"%~dp0bittitan_accounts.exe" server --headed --log --trace %FEATURED_ARGS%',
    'if errorlevel 1 pause'
)
[IO.File]::WriteAllLines((Join-Path $server 'Start-BitTitan.cmd'),$launcher,$utf8)
# Serialize the three approved public values only.
$public=[ordered]@{address=[string]$config.address;client_id=[string]$config.client_id;fingerprint=[string]$config.fingerprint}
foreach ($dir in @($client,$server)) {
    [IO.File]::WriteAllText((Join-Path $dir $settings),($public | ConvertTo-Json),$utf8)
}
foreach ($path in @('bittitan_accounts.exe','LICENSE','THIRD_PARTY_NOTICES.md','third_party')) {
    Copy-Item -LiteralPath (Join-Path $client $path) -Destination $server -Recurse
}

Add-Type -AssemblyName System.IO.Compression.FileSystem
function Write-BitTitanArchive([string]$dir,[string[]]$files) {
    $zip="$dir.zip"
    foreach ($path in $files) {
        $installed=Join-Path $dir $path
        if (!(Test-Path -LiteralPath $installed -PathType Leaf)) { throw "Missing $installed" }
        if ($path -match '\.exe$|^bittitan-foundry-assets/') {
            $source=if ($path -eq 'bittitan.exe') { $ClientExe } else { $path }
            if ((Get-FileHash -LiteralPath $installed).Hash -ne (Get-FileHash -LiteralPath (Join-Path $release $source)).Hash) {
                throw "Release mismatch for $path"
            }
        }
    }
    $staged=@(Get-ChildItem -LiteralPath $dir -File -Force -Recurse)
    if ($staged.Count -ne $files.Count) { throw "Unexpected files in $dir" }
    # CMake can leave empty Go package directories when installing licenses.
    # Add precisely the verified files, keeping ZIP paths portable.
    $output=[IO.Compression.ZipFile]::Open($zip,[IO.Compression.ZipArchiveMode]::Create)
    try {
        foreach ($path in $files) {
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
                $output,(Join-Path $dir $path),$path,[IO.Compression.CompressionLevel]::Optimal)
        }
    } finally { $output.Dispose() }
    $archive=[IO.Compression.ZipFile]::OpenRead($zip)
    try {
        if ($archive.Entries.Count -ne $files.Count) { throw "Incorrect archive file count in $zip" }
        foreach ($entry in $archive.Entries) {
            $path=$entry.FullName.Replace('\','/')
            if ($files -cnotcontains $path) { throw "Unexpected archive entry $path" }
            $stream=$entry.Open()
            try {
                if ((Get-FileHash -InputStream $stream).Hash -ne (Get-FileHash -LiteralPath (Join-Path $dir $path)).Hash) {
                    throw "Archive mismatch for $path"
                }
            } finally { $stream.Dispose() }
        }
    } finally { $archive.Dispose() }
    $hash=(Get-FileHash -LiteralPath $zip).Hash.ToLowerInvariant()
    [IO.File]::WriteAllText("$zip.sha256","$hash  $([IO.Path]::GetFileName($zip))"+[Environment]::NewLine,$utf8)
    "Verified $($files.Count) files in $zip  SHA256 $hash"
}
$common=@('bittitan_accounts.exe',$settings,'LICENSE','THIRD_PARTY_NOTICES.md','third_party/go/GO-LICENSE.txt','third_party/dependencies.lock.json')
$common+=@('github.com/ncruces/go-sqlite3/LICENSE','github.com/ncruces/julianday/LICENSE','github.com/tetratelabs/wazero/LICENSE','github.com/tetratelabs/wazero/NOTICE','golang.org/x/sys/LICENSE') | ForEach-Object { "third_party/go/$_" }
$common+=@('AtkinsonHyperlegibleNext','feather','Jolt','Lua','lucide','miniaudio','SDL3','sol2','stb_image','yaml-cpp') | ForEach-Object { "third_party/licenses/$_.txt" }
$assets=@('concrete','floor','oxide','paint','petrol','steel','regolith','basalt') | ForEach-Object { "bittitan-foundry-assets/$_.png" }
$assets+=@('eden','downtown','basin','range','gauntlet','heavenfall','fissure','olympus','downtown-day','roam','uplink') | ForEach-Object { "bittitan-foundry-assets/map-$_.png" }
$assets+=@('ar','ar2','ar3','smg','smg2','smg3','sniper','lmg','lmg2','lmg3','dmr','rocket','vector','orion','sledge','dart','incoming','rupture','armor','stomp','boot','boot2','boot3','tread','tread2','tread3','pulse','reload','confirm','advance','winch','score','lurch','boom',
           'sparrow','rattler','rattler2','rattler3','rundown','hammer','colossus','thunder','longbow','acquire','locked','tracked','urgent','optics','thermal','expire','spinup',
           'vector2','vector3','orion2','orion3','sledge2','sledge3','longbow2','longbow3','cab','cabHeavy','chip','strike','sniper2','sniper3','shield-break','pilot-hit','pilot-kill','pilot-headshot',
           'heavy-ar','heavy-ar2','heavy-ar3','discharge','capacitor','capacitor2','capacitor3','pistol','pistol2','pistol3',
           'geiger','siren','emp','mortar','napalm',
           'light-ar','light-ar2','light-ar3','ion','ion2','ion3','laser-core','dive',
           'xm64','xm64-2','xm64-3','model2097','model2097-2','model2097-3','f303b','f303b-2','f303b-3','magnum','magnum-2','magnum-3',
           'hf-recall','hf-bridge','hf-freight','hf-hold','hf-retreat','hf-eject','hf-grapple',
           'hf-news1','hf-news2','hf-news3','hf-launch','hf-debris') | ForEach-Object { "bittitan-foundry-assets/$_.wav" }
$assets+=@('scattering.frag','scattering_resolve.frag','water_depth.frag','graphics.vert','graphics.frag','graphics_depth.frag','graphics_filter_depth.frag','scene.vert','scene.frag','scene_world_lighting.frag','scene_shadow.frag','scene_mrt.frag','scene_shadow_mrt.frag') | ForEach-Object { "bittitan-foundry-assets/$_.spv" }
Write-BitTitanArchive $client ($common+$assets+@('bittitan.exe','README.md','.itch.toml'))
Write-BitTitanArchive $server ($common+@('bittitan_host.exe','HOSTING.md','Start-BitTitan.cmd'))
