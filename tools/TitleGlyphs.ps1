$buttons=Read-PS3Sprites "$source/spr_fnt_cmn.farc" 'fnt_cmn'
$pad=[MikuMikuLibrary.Textures.Processing.TextureDecoder]::DecodeToBitmap($buttons.TextureSet.Textures[2])
$pad.RotateFlip([Drawing.RotateFlipType]::RotateNoneFlipY)
$images['buttons']=$pad
foreach($i in 0,1,3,4,12){
 $items+=[pscustomobject]@{Index=$items.Count;Role="Pad$i";Name="SPR_DFS_F_PORT_PAD$i";SourceBitmap=$pad;SourceX=50*$i;SourceY=0;Width=$(if($i -eq 12){48}else{24});Height=26;X=0;Y=0}
}
$font=Read-PS3Sprites "$source/spr_fnt_24.farc" 'fnt_24'
$sheet=[MikuMikuLibrary.Textures.Processing.TextureDecoder]::DecodeToBitmap($font.TextureSet.Textures[0])
$sheet.RotateFlip([Drawing.RotateFlipType]::RotateNoneFlipY)
$bytes=[IO.File]::ReadAllBytes((Join-Path (Split-Path $source) 'fontmap.farc'))
$stream=[IO.MemoryStream]::new($bytes,36,$bytes.Length-36,$false)
$gzip=[IO.Compression.GZipStream]::new($stream,[IO.Compression.CompressionMode]::Decompress)
$out=[IO.MemoryStream]::new()
$gzip.CopyTo($out);$gzip.Dispose();$out.Dispose()
$map=$out.ToArray()
$head=[BitConverter]::ToInt32($map,0x28)
$count=[BitConverter]::ToInt32($map,$head+20)
$start=[BitConverter]::ToInt32($map,$head+24)
if($count -ne 7218 -or $map[$head+6] -ne 26){throw 'Unexpected DIVA F font map'}
$codes=for($i=0;$i -lt $count;$i++){[BitConverter]::ToUInt16($map,$start+8*$i)}
if(($codes | Sort-Object -Unique).Count -ne $count){throw 'Invalid font map'}
Set-Content "$PSScriptRoot/../build/FGlyphs.inc" ($codes -join ",\n").Replace('\n',"`n")

