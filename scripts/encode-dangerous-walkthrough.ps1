param(
    [Parameter(Mandatory=$true)][string]$CaptureDir,
    [Parameter(Mandatory=$true)][string]$OutputPath,
    [string]$Ffmpeg = '.tools/video-0.5.2/ffmpeg.exe'
)
$ErrorActionPreference = 'Stop'

# The native recorder produces 24 synchronized BMP frames/sec and its mixer WAV.
$frames = @(Get-ChildItem -LiteralPath $CaptureDir -File -Filter 'frame-*.bmp')
$wav = Join-Path $CaptureDir 'walkthrough.wav'
if ($frames.Count -ne 912 -or -not (Test-Path -LiteralPath $wav)) {
    throw "Expected full 38-second capture (912 frames and game audio); got $($frames.Count) frames"
}
for ($i=0; $i -lt $frames.Count; $i++) {
    if (-not (Test-Path -LiteralPath (Join-Path $CaptureDir ('frame-{0:D4}.bmp' -f $i)))) {
        throw "Capture is missing native frame $i"
    }
}
$source = Join-Path $CaptureDir 'frame-%04d.bmp'
$ffargs = @('-hide_banner','-loglevel','warning','-y','-framerate','24','-start_number','0',
    '-i',$source,'-i',$wav,'-map','0:v:0','-map','1:a:0',
    '-vf','format=yuv420p,fade=t=in:st=0:d=0.33,fade=t=out:st=37.42:d=0.58',
    '-af','afade=t=in:st=0:d=0.33,afade=t=out:st=37.42:d=0.58',
    '-c:v','libx264','-preset','fast','-crf','20','-pix_fmt','yuv420p',
    '-c:a','aac','-b:a','144k','-movflags','+faststart','-t','38',$OutputPath)
& $Ffmpeg @ffargs
if ($LASTEXITCODE -ne 0) { throw 'Could not encode the Birch walkthrough' }
& $Ffmpeg -hide_banner -loglevel error -i $OutputPath -map '0:v:0' -map '0:a:0' -f null -
if ($LASTEXITCODE -ne 0) { throw 'Could not fully decode the exported walkthrough' }
Get-Item -LiteralPath $OutputPath | Select-Object FullName, Length
