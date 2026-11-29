# Speak every line of lines.txt with a Windows speech voice into
# voice/<id>.wav (Windows only; Windows.Media.SpeechSynthesis, so the
# George, Hazel and Susan voices are reachable). These are stand-ins: replace
# any voice/<id>.wav with a real recording and rerun build_media.sh.
#
# usage: powershell -ExecutionPolicy Bypass -File campaigns/testbed/media/voice.ps1
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$outDir = Join-Path $here 'voice'
New-Item -ItemType Directory -Force $outDir | Out-Null

$null = [Windows.Media.SpeechSynthesis.SpeechSynthesizer, Windows.Media, ContentType = WindowsRuntime]
$null = [Windows.Storage.Streams.DataReader, Windows.Storage.Streams, ContentType = WindowsRuntime]
Add-Type -AssemblyName System.Runtime.WindowsRuntime
$asTask = ([System.WindowsRuntimeSystemExtensions].GetMethods() | Where-Object {
    $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and
    $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1' })[0]
function Wait-Op($op, [Type]$type) {
    $task = $asTask.MakeGenericMethod($type).Invoke($null, @($op))
    $task.Wait(-1) | Out-Null
    $task.Result
}

$synth = New-Object Windows.Media.SpeechSynthesis.SpeechSynthesizer
$voices = [Windows.Media.SpeechSynthesis.SpeechSynthesizer]::AllVoices

foreach ($line in Get-Content (Join-Path $here 'lines.txt')) {
    if ($line -match '^\s*(#|$)') { continue }
    $parts = $line -split '\|', 3 | ForEach-Object { $_.Trim() }
    $id, $voiceName, $text = $parts
    $voice = $voices | Where-Object { $_.DisplayName -like "*$voiceName*" } | Select-Object -First 1
    if (-not $voice) { throw "no voice like '$voiceName' for $id" }
    $synth.Voice = $voice
    $stream = Wait-Op ($synth.SynthesizeTextToStreamAsync($text)) ([Windows.Media.SpeechSynthesis.SpeechSynthesisStream])
    $reader = New-Object Windows.Storage.Streams.DataReader($stream.GetInputStreamAt(0))
    $size = [uint32]$stream.Size
    Wait-Op ($reader.LoadAsync($size)) ([uint32]) | Out-Null
    $bytes = New-Object byte[] $size
    $reader.ReadBytes($bytes)
    [System.IO.File]::WriteAllBytes((Join-Path $outDir "$id.wav"), $bytes)
    "{0,-8} {1,-7} {2} bytes" -f $id, $voiceName, $size
}
