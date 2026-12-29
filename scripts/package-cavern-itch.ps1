# Package the already-built Cavern Windows Release for itch. No upload.
param([string]$Version='0.22.0',[ValidatePattern('^[a-z][a-z0-9-]{0,23}$')][string]$BuildLabel)
$ErrorActionPreference='Stop'
if($Version -notmatch '^\d+\.\d+\.\d+(?:\.\d+)?$'){throw 'Expected a numeric game version.'}
$root=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$build=Join-Path $root 'build/windows-release'
$release=Join-Path $build 'Release'
$manifest = Get-Content -LiteralPath (Join-Path $build 'birch-build-Release.json') -Raw | ConvertFrom-Json
if ($manifest.scope -notin @('dc', 'active')) {
    throw 'Wrong build scope. Run scripts/build.py --scope dc before packaging.'
}
$cmake=Join-Path $root '.tools/python/cmake/data/bin/cmake.exe'
if(-not (Test-Path -LiteralPath $cmake)){ $cmake=(Get-Command cmake -ErrorAction Stop).Source }
$out=Join-Path $root 'artifacts/itch'
$name="Dangerous-Cavern-$Version-windows-x64"
if($BuildLabel){$name+="-$BuildLabel"}
$folder=Join-Path $out $name
$zip=Join-Path $out "$name.zip"
if((Test-Path -LiteralPath $folder) -or (Test-Path -LiteralPath $zip)){throw 'Package already exists; move it out of the way before restaging.'}
$versionText = & (Join-Path $release 'dangerous_cavern.exe') --version
if($LASTEXITCODE -ne 0 -or -not "$versionText".StartsWith("Dangerous Cavern $Version | ")){
    throw "Build version mismatch. Expected Dangerous Cavern $Version, got $versionText"
}
foreach($component in @('dangerous_cavern_host.exe','dangerous_cavern_accounts.exe')){
    $game = & (Join-Path $release $component) --game-id
    if ($LASTEXITCODE -ne 0 -or "$game" -cne 'dangerous_cavern') {
        throw "Wrong game identity for $component."
    }
    $builtVersion = & (Join-Path $release $component) --version
    if($LASTEXITCODE -ne 0 -or "$builtVersion" -cne $Version){
        throw "Rebuild the matching game, host and account service for $Version before packaging."
    }
}
$settings = Join-Path $release 'multiplayer.json'
if(-not (Test-Path -LiteralPath $settings -PathType Leaf)){throw 'Prepare multiplayer.json on the designated host with dangerous_cavern_accounts.exe setup before packaging.'}
$public = Get-Content -Raw -LiteralPath $settings | ConvertFrom-Json
$keys = @($public.PSObject.Properties.Name | Sort-Object)
if(($keys -join ',') -cne 'address,client_id,fingerprint' -or
   $public.client_id -cne '1581133885113114736' -or $public.address -notmatch '^[A-Za-z0-9.-]+:[0-9]{1,5}$' -or
   $public.fingerprint -cnotmatch '^[A-Za-z0-9_-]{43}$'){throw 'Invalid or unexpected multiplayer settings.'}
[IO.Directory]::CreateDirectory($out)|Out-Null
& $cmake --install $build --config Release --component DangerousCavern --prefix $folder
if($LASTEXITCODE -ne 0){throw 'CMake install failed'}
Copy-Item -LiteralPath $settings -Destination (Join-Path $folder 'multiplayer.json')
$manifest=@('[[actions]]','name = "play"','path = "dangerous_cavern.exe"','platform = "windows"','','[[prereqs]]','name = "vcredist-v14-x64"','')
$utf8=[Text.UTF8Encoding]::new($false)
[IO.File]::WriteAllLines((Join-Path $folder '.itch.toml'),$manifest,$utf8)
$game=@('multiplayer.json','dangerous_cavern.exe','dangerous_cavern_accounts.exe','world-packs/dangerous-cavern.birchpack','world-packs/cavern-vertical.birchpack')
$required=$game+@('games/dangerous_cavern/art/swallow.png','games/dangerous_cavern/art/dc-strange-shore.png','.itch.toml','README.md','third_party/go/GO-LICENSE.txt','LICENSE','engine/assets/world_items.lua','games/dangerous_cavern/audio/wand-flux.wav','games/dangerous_cavern/audio/wand-ice.wav','games/dangerous_cavern/audio/wand-fire.wav','games/dangerous_cavern/audio/music-town.wav','games/dangerous_cavern/audio/music-town-night.wav','games/dangerous_cavern/audio/music-woods-night.wav','games/dangerous_cavern/audio/music-woods.wav','games/dangerous_cavern/audio/music-dungeon.wav','games/dangerous_cavern/audio/enemy-giant.wav','games/dangerous_cavern/audio/enemy-burrower.wav','games/dangerous_cavern/audio/enemy-spore.wav','games/dangerous_cavern/audio/enemy-shade.wav','games/dangerous_cavern/audio/enemy-lightning.wav','games/dangerous_cavern/audio/player-hurt.wav','games/dangerous_cavern/audio/shell-clack.wav','games/dangerous_cavern/audio/level-up.wav','games/dangerous_cavern/audio/skill-bite.wav','games/dangerous_cavern/audio/skill-reel.wav','games/dangerous_cavern/audio/skill-chop.wav','games/dangerous_cavern/audio/skill-sizzle.wav')
$shaders=@('scene.vert.spv','scene.frag.spv','scene_world_lighting.frag.spv','scene_shadow.frag.spv',
    'scattering.frag.spv','scattering_resolve.frag.spv','water_depth.frag.spv',
    'graphics.vert.spv','graphics.frag.spv','graphics_depth.frag.spv','graphics_filter_depth.frag.spv','scene.metal')
foreach($shader in $shaders){
    $path="engine/shaders/$shader"
    $required+=$path
    if((Get-FileHash -LiteralPath (Join-Path $folder $path)).Hash -ne (Get-FileHash -LiteralPath (Join-Path $root $path)).Hash){
        throw "Installed shader mismatch: $path"
    }
}
foreach($path in $required){
    if(-not (Test-Path -LiteralPath (Join-Path $folder $path) -PathType Leaf)){throw "Missing installed file: $path"}
}
foreach($path in $game){
    if((Get-FileHash -LiteralPath (Join-Path $folder $path)).Hash -ne (Get-FileHash -LiteralPath (Join-Path $release $path)).Hash){throw "Source mismatch: $path"}
}
Add-Type -AssemblyName System.IO.Compression.FileSystem
[IO.Compression.ZipFile]::CreateFromDirectory($folder,$zip,[IO.Compression.CompressionLevel]::Optimal,$false)
$z=[IO.Compression.ZipFile]::OpenRead($zip)
try{
    $entries=@($z.Entries | ForEach-Object {$_.FullName.Replace('\','/')})
    foreach($path in $required){if($entries -cnotcontains $path){throw "Missing archive root entry: $path"}}
    foreach($shader in $shaders){
        $path="engine/shaders/$shader"
        $stream=$z.Entries[[array]::IndexOf($entries,$path)].Open()
        try{
            if((Get-FileHash -InputStream $stream).Hash -ne (Get-FileHash -LiteralPath (Join-Path $root $path)).Hash){
                throw "Archive shader mismatch: $path"
            }
        }finally{$stream.Dispose()}
    }
    if($entries | Where-Object {$_ -match '(?i)\.(ed25519|key|pem|pending|dcp|pdb|lib|ttf|otf|sqlite3|db|cxx|cpp|hpp)$'}){throw 'Unexpected source, debug file, personal font or profile.'}
    if($entries -match "(?i)(?:^|/)(dangerous_cavern_(host|reports)[.]exe|HOSTING[.]md|reports[.]host)$"){throw "Host-only file in the client package."}
    "Verified $($entries.Count) ZIP entries."
}finally{$z.Dispose()}
$notes = if ($BuildLabel) { "$name.md" } else { 'ITCH-RELEASE.md' }
[IO.File]::WriteAllLines((Join-Path $out $notes),@(
    "# Dangerous Cavern $Version",
    '- Developer: Birch Labs',
    '- Platform: Windows x64',
    "- Local build: $name.zip",
    '- Cover: Dangerous-Cavern-cover.png (set separately on the itch project)',
    '- Default itch action: Play',
    '- Multiplayer uses one five-player Discord server. Public settings are in multiplayer.json.',
    '- Client ZIP only. Deploy the matching native host separately.',
    '',
    'This package was built locally. Nothing has been uploaded or published.'
),$utf8)
Get-Item -LiteralPath $zip | Select-Object FullName,Length
$checksum=Get-FileHash -LiteralPath $zip -Algorithm SHA256
[IO.File]::WriteAllText("$zip.sha256", ($checksum.Hash.ToLowerInvariant() + "  $name.zip" + [Environment]::NewLine), $utf8)
$checksum
