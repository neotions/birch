# Package the already-built Cavern Windows Release for itch. No upload.
param([string]$Version='0.1.1',[ValidatePattern('^[a-z][a-z0-9-]{0,23}$')][string]$BuildLabel)
$ErrorActionPreference='Stop'
if($Version -notmatch '^\d+\.\d+\.\d+$'){throw 'Expected a numeric game version.'}
$root=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$build=Join-Path $root 'build/windows-release'
$release=Join-Path $build 'Release'
$cmake=Join-Path $root '.tools/python/cmake/data/bin/cmake.exe'
if(-not (Test-Path -LiteralPath $cmake)){ $cmake=(Get-Command cmake -ErrorAction Stop).Source }
$out=Join-Path $root 'artifacts/itch'
$name="Dangerous-Cavern-$Version-windows-x64"
if($BuildLabel){$name+="-$BuildLabel"}
$folder=Join-Path $out $name
$zip=Join-Path $out "$name.zip"
if((Test-Path -LiteralPath $folder) -or (Test-Path -LiteralPath $zip)){throw 'Package already exists; move it out of the way before restaging.'}
[IO.Directory]::CreateDirectory($out)|Out-Null
& $cmake --install $build --config Release --component DangerousCavern --prefix $folder
if($LASTEXITCODE -ne 0){throw 'CMake install failed'}
$manifest=@('[[actions]]','name = "play"','path = "dangerous_cavern.exe"','platform = "windows"','','[[prereqs]]','name = "vcredist-v14-x64"','')
$utf8=[Text.UTF8Encoding]::new($false)
[IO.File]::WriteAllLines((Join-Path $folder '.itch.toml'),$manifest,$utf8)
$game=@('dangerous_cavern.exe','world-packs/dangerous-cavern.birchpack','world-packs/cavern-vertical.birchpack')
$required=$game+@('.itch.toml','LICENSE','engine/assets/world_items.lua','games/dangerous_cavern/audio/wand-flux.wav','games/dangerous_cavern/audio/wand-ice.wav','games/dangerous_cavern/audio/wand-fire.wav','games/dangerous_cavern/audio/music-town.wav','games/dangerous_cavern/audio/music-woods.wav','games/dangerous_cavern/audio/music-dungeon.wav','games/dangerous_cavern/audio/enemy-giant.wav','games/dangerous_cavern/audio/enemy-burrower.wav','games/dangerous_cavern/audio/enemy-spore.wav','games/dangerous_cavern/audio/enemy-shade.wav','games/dangerous_cavern/audio/enemy-lightning.wav','games/dangerous_cavern/audio/player-hurt.wav')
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
    if($entries | Where-Object {$_ -match '(?i)\.(pdb|lib|ttf|otf|sqlite3|db|cxx|cpp|hpp)$'}){throw 'Unexpected source, debug file, personal font or profile.'}
    "Verified $($entries.Count) ZIP entries."
}finally{$z.Dispose()}
[IO.File]::WriteAllLines((Join-Path $out 'ITCH-RELEASE.md'),@(
    "# Dangerous Cavern $Version",
    '- Developer: Birch Labs',
    '- Platform: Windows x64',
    "- Local build: $name.zip",
    '- Cover: Dangerous-Cavern-cover.png (set separately on the itch project)',
    '- Default itch action: Play',
    '',
    'This package was built locally. Nothing has been uploaded or published.'
),$utf8)
Get-Item -LiteralPath $zip | Select-Object FullName,Length
Get-FileHash -LiteralPath $zip