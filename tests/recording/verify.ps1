param(
    [Parameter(Mandatory)] [string]$Harness,
    [Parameter(Mandatory)] [string]$Ffmpeg,
    [Parameter(Mandatory)] [string]$Ffprobe,
    [Parameter(Mandatory)] [string]$Output
)
$ErrorActionPreference = 'Stop'

function Assert($condition, [string]$message) {
    if (!$condition) { throw $message }
}

function Probe-Clip([string]$file, [int]$width, [int]$height, [double]$duration, [bool]$hasAudio) {
    $json = & $Ffprobe -v error -show_streams -show_format -of json $file
    Assert ($LASTEXITCODE -eq 0) "ffprobe failed for $file"
    $media = ($json -join [Environment]::NewLine) | ConvertFrom-Json
    $video = @($media.streams | Where-Object codec_type -eq 'video')
    $audio = @($media.streams | Where-Object codec_type -eq 'audio')
    Assert ($video.Count -eq 1) 'Expected one video stream'
    Assert ($video[0].codec_name -eq 'h264' -and $video[0].pix_fmt -eq 'yuv420p') 'Unexpected video format'
    Assert ($video[0].width -eq $width -and $video[0].height -eq $height) 'Unexpected dimensions'
    Assert ($video[0].r_frame_rate -eq '30/1') 'Unexpected video frame rate'
    Assert ([int]$video[0].nb_frames -eq [int]($duration * 30)) 'Unexpected video frame count'
    Assert ([Math]::Abs([double]$media.format.duration - $duration) -lt 0.05) 'Unexpected MP4 duration'
    Assert ($audio.Count -eq [int]$hasAudio) 'Unexpected audio stream count'
    if ($hasAudio) {
        Assert ($audio[0].codec_name -eq 'aac' -and $audio[0].sample_rate -eq 48000 -and $audio[0].channels -eq 2) 'Unexpected audio format'
        Assert ([Math]::Abs([double]$audio[0].duration - $duration) -lt 0.035) 'Unexpected audio duration'
    }

    $bytes = [IO.File]::ReadAllBytes($file)
    $atoms = @()
    for ($i = 0; $i + 8 -le $bytes.Length;) {
        $size = [int]$bytes[$i] * 16777216 + [int]$bytes[$i+1] * 65536 +
                [int]$bytes[$i+2] * 256 + [int]$bytes[$i+3]
        Assert ($size -ge 8 -and $size -le $bytes.Length - $i) 'Invalid synthetic clip atom size'
        $atoms += [Text.Encoding]::ASCII.GetString($bytes, $i+4, 4)
        $i += $size
    }
    Assert (($atoms -contains 'moov') -and ($atoms -contains 'mdat') -and
            [Array]::IndexOf($atoms, 'moov') -lt [Array]::IndexOf($atoms, 'mdat')) 'Clip is missing fast-start atom order'
}

$trial = Join-Path $Output ('run-é ' + [Guid]::NewGuid().ToString('N'))
& $Harness $trial $Ffmpeg
Assert ($LASTEXITCODE -eq 0) 'Native recorder harness failed'
$av = [IO.File]::ReadAllText((Join-Path $trial 'av.txt'))
$videoOnly = [IO.File]::ReadAllText((Join-Path $trial 'video.txt'))
Probe-Clip $av 1280 720 2.0 $true
Probe-Clip $videoOnly 320 180 0.5 $false

$preview = Join-Path $trial 'synthetic-preview.png'
$pixelData = Join-Path $trial 'orientation.rgb'
$audioData = Join-Path $trial 'decoded.pcm'
& $Ffmpeg -v error -i $av -frames:v 1 -y $preview
Assert ($LASTEXITCODE -eq 0 -and (Test-Path -LiteralPath $preview)) 'Could not decode diagnostic image'
& $Ffmpeg -v error -i $av -frames:v 1 -pix_fmt rgb24 -f rawvideo -y $pixelData
Assert ($LASTEXITCODE -eq 0) 'Could not decode video pixels'
$pixels = [IO.File]::ReadAllBytes($pixelData)
Assert ($pixels[0] -gt 220 -and $pixels[2] -lt 30 -and
        $pixels[-3] -lt 30 -and $pixels[-1] -gt 220) 'BGRA color, stride or row orientation is incorrect'
& $Ffmpeg -v error -i $av -vn -f s16le -y $audioData
Assert ($LASTEXITCODE -eq 0) 'Could not decode AAC'
$samples = [IO.File]::ReadAllBytes($audioData)
function Mean-Pcm([double]$start, [double]$end) {
    $sum = 0.0
    $first = [int]($start * 48000)
    $last = [int]($end * 48000)
    for ($i = $first; $i -lt $last; $i++) {
        $sum += [Math]::Abs([int][BitConverter]::ToInt16($samples, $i * 4))
    }
    return $sum / ($last - $first)
}
Assert ((Mean-Pcm 0.05 0.15) -lt 100 -and (Mean-Pcm 0.25 0.35) -gt 3000) 'Initial PCM offset is incorrect'
Assert ((Mean-Pcm 1.008 1.021) -lt 700 -and (Mean-Pcm 1.05 1.15) -gt 3000) 'PCM gap placement is incorrect'
Write-Host "Verified clips and decoded diagnostic image in $trial"
