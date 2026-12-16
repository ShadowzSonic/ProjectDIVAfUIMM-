param([Parameter(Mandatory)][string]$Disc, [string]$Output = "$PSScriptRoot/../build/sys_kettei.wav")
$ErrorActionPreference='Stop'
$data=[IO.File]::ReadAllBytes((Join-Path $Disc 'PS3_GAME/USRDIR/rom/sound/cmn_all.farc'))
function Read-BigEndianInt([int]$at){
    [Net.IPAddress]::NetworkToHostOrder([BitConverter]::ToInt32($data,$at))
}
if([Text.Encoding]::ASCII.GetString($data,0,4) -cne 'FArc'){throw 'Expected FArc'}
$end=8+(Read-BigEndianInt 4)
if($end -gt $data.Length){throw 'Invalid archive length'}
for($pos=12;$pos -lt $end;){
    $zero=[Array]::IndexOf($data,[byte]0,$pos)
    if($zero -lt $pos -or $zero+9 -gt $end){throw 'Invalid sound archive entry'}
    $name=[Text.Encoding]::ASCII.GetString($data,$pos,($zero-$pos))
    $pos=$zero+9
    if($name -cne 'sys_kettei.vag'){continue}
    $start=Read-BigEndianInt ($zero+1)
    $size=Read-BigEndianInt ($zero+5)
    if($start -lt $end -or $size -lt 48 -or $size+$start -gt $data.Length -or
       [Text.Encoding]::ASCII.GetString($data,$start,4) -cne 'VAGp'){throw 'Invalid VAG stream'}
    $vag=[IO.Path]::ChangeExtension($Output,'vag')
    [IO.File]::WriteAllBytes($vag,$data[$start..($start+$size-1)])
    ffmpeg -v error -y -i $vag -af volume=0.55 -c:a pcm_s16le $Output
    if($LASTEXITCODE){throw 'Could not convert confirmation cue'}
    return
}
throw 'Missing sys_kettei.vag'
