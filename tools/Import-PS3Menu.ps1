param(
    [Parameter(Mandatory)][string]$Disc,
    [Parameter(Mandatory)][string]$MikuMikuLibrary,
    [Parameter(Mandatory)][string]$Output
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
[void][Reflection.Assembly]::LoadFrom((Resolve-Path -LiteralPath $MikuMikuLibrary).Path)

function Read-Be32([byte[]]$Bytes, [int]$Offset) {
    [uint32]$Bytes[$Offset] * 16777216 + [uint32]$Bytes[$Offset + 1] * 65536 +
        [uint32]$Bytes[$Offset + 2] * 256 + [uint32]$Bytes[$Offset + 3]
}

function Read-PS3Sprites([string]$Path, [string]$Group) {
    $bytes = [IO.File]::ReadAllBytes($Path)
    if ([Text.Encoding]::ASCII.GetString($bytes, 0, 4) -cne 'FArC') {
        throw "Unexpected archive format in $Path"
    }
    $nameEnd = [Array]::IndexOf($bytes, [byte]0, 12)
    if ($nameEnd -lt 12 -or [Text.Encoding]::ASCII.GetString($bytes, 12, ($nameEnd - 12)) -cne "spr_$Group.bin") {
        throw "Unexpected sprite entry in $Path"
    }
    $offset = Read-Be32 $bytes ($nameEnd + 1)
    $compressed = Read-Be32 $bytes ($nameEnd + 5)
    $expected = Read-Be32 $bytes ($nameEnd + 9)
    $entry = [IO.MemoryStream]::new($bytes, $offset, $compressed, $false)
    $decoded = [IO.MemoryStream]::new()
    $gzip = [IO.Compression.GZipStream]::new($entry, [IO.Compression.CompressionMode]::Decompress)
    try {
        $gzip.CopyTo($decoded)
        if ($decoded.Length -ne $expected) { throw "Truncated sprite entry in $Path" }
        $decoded.Position = 0
        $set = [MikuMikuLibrary.Sprites.SpriteSet]::new()
        $set.Load($decoded, $true)
        $set
    } finally {
        $gzip.Dispose()
        $decoded.Dispose()
    }
}

$source = Join-Path (Resolve-Path -LiteralPath $Disc).Path 'PS3_GAME/USRDIR/rom/2d'
$roles = @(Get-Content (Join-Path $PSScriptRoot '../src/f_sprites.inc') | ForEach-Object {
    if ($_ -notmatch '^F_SPRITE\((\w+), (\w+), (\w+)\)$') { throw "Invalid sprite mapping $_" }
    [pscustomobject]@{ Role = $Matches[1]; Group = $Matches[2]; Source = $Matches[3] }
})

$sets = @{}
$images = @{}
$items = for ($index = 0; $index -lt $roles.Count; $index++) {
    $role = $roles[$index]
    if (!$sets.ContainsKey($role.Group)) {
        $setPath = Join-Path $source "spr_$($role.Group).farc"
        $sets[$role.Group] = Read-PS3Sprites $setPath $role.Group
    }
    $set = $sets[$role.Group]
    $sprite = @($set.Sprites.Where({ $_.Name -ceq $role.Source }))
    if ($sprite.Count -ne 1) { throw "Expected one source sprite for $($role.Role)" }
    $sprite = $sprite[0]
    $key = "$($role.Group)/$($sprite.TextureIndex)"
    if (!$images.ContainsKey($key)) {
        $bitmap = [MikuMikuLibrary.Textures.Processing.TextureDecoder]::DecodeToBitmap(
            $set.TextureSet.Textures[$sprite.TextureIndex])
        $bitmap.RotateFlip([Drawing.RotateFlipType]::RotateNoneFlipY)
        $images[$key] = $bitmap
    }
    [pscustomobject]@{
        Index = $index; Role = $role.Role; Name = "SPR_DFS_F_PORT_$($role.Role.ToUpperInvariant())"
        SourceBitmap = $images[$key]; SourceX = [int]$sprite.X; SourceY = [int]$sprite.Y
        Width = [int]$sprite.Width; Height = [int]$sprite.Height; X = 0; Y = 0
    }
}

. (Join-Path $PSScriptRoot 'TitleGlyphs.ps1')
. (Join-Path $PSScriptRoot 'DialogFrame.ps1')
. (Join-Path $PSScriptRoot 'SelectorHeader.ps1')
# Bake the three slices before filtering so their inner edges never sample transparency.
$panel=[Drawing.Bitmap]::new(368,290)
$parts=1..3 | ForEach-Object { $n=$_; $items | Where-Object Role -eq "S_FRM_SONG2_0$n" }
for($px=0;$px -lt 368;$px++){
    if($px -lt 24){$part=$parts[0];$col=$px}
    elseif($px -ge 344){$part=$parts[2];$col=$px-344}
    else{$part=$parts[1];$col=5}
    for($py=0;$py -lt 290;$py++){
        $panel.SetPixel($px,$py,$part.SourceBitmap.GetPixel(($part.SourceX+$col),($part.SourceY+$py)))
    }
}
$images['scorePanel']=$panel
$parts[0].SourceBitmap=$panel
$parts[0].SourceX=$parts[0].SourceY=0
$parts[0].Width=368
$atlasWidth = 4096
$atlasHeight = 4096
$atlas = [Drawing.Bitmap]::new($atlasWidth, $atlasHeight)
$canvas = [Drawing.Graphics]::FromImage($atlas)
$canvas.CompositingMode = [Drawing.Drawing2D.CompositingMode]::SourceCopy
$x = 4
$y = 4
$rowHeight = 0
foreach ($item in $items | Sort-Object -Property Height -Descending -Stable) {
    if ($x + $item.Width + 4 -gt $atlasWidth) {
        $x = 4
        $y += $rowHeight + 8
        $rowHeight = 0
    }
    if ($y + $item.Height + 4 -gt $atlasHeight) { throw 'The PS3 sprite atlas is full.' }
    $item.X = $x
    $item.Y = $y
    $canvas.DrawImage($item.SourceBitmap, [Drawing.Rectangle]::new($x, $y, $item.Width, $item.Height),
        $item.SourceX, $item.SourceY, $item.Width, $item.Height, [Drawing.GraphicsUnit]::Pixel)
    # Pad the stretched frame strips with their edge rows to prevent gaps.
    if ($item.Role -in 'ListFrameTop','ListFrameSide','ListFrameBottom','TabBase','Header') {
        foreach($edge in 0,($item.Height-1)){
            $pad=if($edge){1}else{-1}
            for($col=0;$col -lt $item.Width;$col++){
                $atlas.SetPixel(($x+$col),($y+$edge+$pad),$atlas.GetPixel(($x+$col),($y+$edge)))
            }
        }
    }
    $x += $item.Width + 8
    $rowHeight = [Math]::Max($rowHeight, $item.Height)
}
if($y+$rowHeight -gt 2480){throw 'No space for font sheet'}
$canvas.DrawImageUnscaled($sheet,0,2884)
# Reconstruct full cells before scaling. The FMH3 offsets are spacing metrics,
# and clipping to them drops the antialiased left stems on the Western sheet.
$canvas.InterpolationMode=[Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
$canvas.PixelOffsetMode=[Drawing.Drawing2D.PixelOffsetMode]::Half

$metrics=for($i=0;$i -lt 95;$i++){
    $left=26;$right=-1
    for($xx=0;$xx -lt 26;$xx++){
        for($yy=0;$yy -lt 26;$yy++){
            if($sheet.GetPixel(($i*26+$xx),$yy).A -ge 18){
                $left=[Math]::Min($left,$xx);$right=$xx;break
            }
        }
    }
    if($right -lt 0){$left=0;$right=6}
    $w=$right-$left+1
    "{$left,$w},"
}
Set-Content "$PSScriptRoot/../build/FSpacing.inc" $metrics
for($row=0;$row -lt 3;$row++){
    $canvas.DrawImage($sheet,[Drawing.Rectangle]::new(0,(2480+130*$row),3328,104),(832*$row),0,832,26,[Drawing.GraphicsUnit]::Pixel)
}
# Increase contrast on the resampled edge coverage while keeping fine stems intact.
$canvas.Flush()
for($r=0;$r -lt 3;$r++){
    for($gy=2480+130*$r;$gy -lt 2584+130*$r;$gy++){
        for($gx=0;$gx -lt 3328;$gx++){
            $a=[int]$atlas.GetPixel($gx,$gy).A
            if(!$a){continue}
            $cellY=$gy-2480-130*$r
            $cellX=$gx%104
            $isR=$r -eq 2 -and [int][Math]::Floor($gx/104) -eq 18
            $alpha=if($cellX -lt 2 -or $cellX -ge 102 -or $cellY -lt 2 -or $cellY -ge 102 -or ($isR -and $cellY -ge 90)){
                0
            }else{[Math]::Clamp([int](($a-100)*1.34+115),0,255)}
            $atlas.SetPixel($gx,$gy,[Drawing.Color]::FromArgb($alpha,255,255,255))
        }
    }
}
$sheet.Dispose()
$offset=$items.Count
$glyphs=for($i=0;$i -lt $count;$i++){
    $pos=$start+8*$i
    $gx=26*$map[$pos+4];$gy=2884+26*$map[$pos+5];$size=26
    if($i -lt 95){$gx=104*($i%32);$gy=2480+130*[Math]::Floor($i/32);$size=104}
    [pscustomobject]@{Index=$offset+$i;Name="SPR_DFS_F_PORT_FONT_$($codes[$i])"
        X=$gx;Y=$gy;Width=$size;Height=$size}
}
$items+=$glyphs
$canvas.Dispose()
foreach ($bitmap in $images.Values) { $bitmap.Dispose() }

$dst = [MikuMikuLibrary.Sprites.SpriteSet]::new()
$dst.Format = [MikuMikuLibrary.IO.BinaryFormat]::DT
$atlas.RotateFlip([Drawing.RotateFlipType]::RotateNoneFlipY)
$dst.TextureSet.Textures.Add([MikuMikuLibrary.Textures.Processing.TextureEncoder]::EncodeFromBitmap(
    $atlas, [MikuMikuLibrary.Textures.TextureFormat]::RGBA8, $false))
$atlas.Dispose()

$db = [MikuMikuLibrary.Databases.SpriteDatabase]::new()
$entry = [MikuMikuLibrary.Databases.SpriteSetInfo]::new()
$entry.Id = 0x5D170510
$entry.Name = 'SPR_DFS_F_PORT'
$entry.FileName = 'spr_dfs_f_port.bin'
$textureInfo = [MikuMikuLibrary.Databases.SpriteTextureInfo]::new()
$textureInfo.Id = $entry.Id + 0x3000
$textureInfo.Name = 'SPRTEX_DFS_F_PORT'
$textureInfo.Index = 0
$entry.Textures.Add($textureInfo)
foreach ($item in $items) {
    $sprite = [MikuMikuLibrary.Sprites.Sprite]::new()
    $sprite.Name = $item.Name
    $sprite.ResolutionMode = [MikuMikuLibrary.Sprites.ResolutionMode]::HDTV1080
    $sprite.X = $item.X
    $sprite.Y = $item.Y
    $sprite.Width = $item.Width
    $sprite.Height = $item.Height
    $sprite.RectangleBegin = [Numerics.Vector2]::new(($item.X / $atlasWidth), ($item.Y / $atlasHeight))
    $sprite.RectangleEnd = [Numerics.Vector2]::new((($item.X + $item.Width) / $atlasWidth),
        (($item.Y + $item.Height) / $atlasHeight))
    $dst.Sprites.Add($sprite)
    $info = [MikuMikuLibrary.Databases.SpriteInfo]::new()
    $info.Id = $entry.Id + 1 + $item.Index
    $info.Index = $item.Index
    $info.Name = $item.Name
    $entry.Sprites.Add($info)
}
$db.SpriteSets.Add($entry)

$fullOutput = New-Item -ItemType Directory -Path $Output -Force
$data = [IO.MemoryStream]::new()
$archive = [MikuMikuLibrary.Archives.FarcArchive]::new()
try {
    $dst.Save($data, $true)
    $data.Position = 0
    $archive.IsCompressed = $true
    $archive.Add($entry.FileName, $data, $true, [MikuMikuLibrary.Archives.ConflictPolicy]::RaiseError)
    $archive.Save((Join-Path $fullOutput.FullName 'spr_dfs_f_port.farc'))
    . (Join-Path $PSScriptRoot 'GameplayArt.ps1')
    $db.Save((Join-Path $fullOutput.FullName 'mod_spr_db.bin'))
} finally {
    $archive.Dispose()
    $data.Dispose()
}
"Imported $($items.Count) original Project DIVA f menu sprites."


