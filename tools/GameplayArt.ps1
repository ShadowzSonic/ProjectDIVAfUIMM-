# One small gameplay atlas. Each slot has the size of the corresponding
# Steam sprite, so animations, anchors and digit advances stay in the engine.
& {
    $set=Read-PS3Sprites "$source/spr_gam_cmn.farc" gam_cmn
    $gaugeAet=[MikuMikuLibrary.Aets.AetSet]::new()
    $gaugeAet.Load("$source/aet_gam_cmn.bin")
    $gaugeRoot=$gaugeAet.Scenes.Where({$_.Name -ceq 'MAIN'})[0].Compositions[-1]
    $images=@{}
    $atlas=[Drawing.Bitmap]::new(2048,2048)
    $g=[Drawing.Graphics]::FromImage($atlas)
    $g.PixelOffsetMode='Half'
    $g.InterpolationMode='HighQualityBicubic'
    $dst=[MikuMikuLibrary.Sprites.SpriteSet]::new()
    $dst.Format=[MikuMikuLibrary.IO.BinaryFormat]::DT
    $entry=[MikuMikuLibrary.Databases.SpriteSetInfo]::new()
    $entry.Id=0x5D174510
    $entry.Name='SPR_DFS_HUD'
    $entry.FileName='spr_dfs_hud.bin'
    $tex=[MikuMikuLibrary.Databases.SpriteTextureInfo]::new()
    $tex.Id=$entry.Id+256
    $tex.Index=0
    $tex.Name='SPRTEX_DFS_HUD'
    $entry.Textures.Add($tex)
    $x=4;$y=4;$row=0
    foreach($line in Get-Content (Join-Path $PSScriptRoot '../src/hud_map.inc')){
        if($line -notmatch '^(?:HUD|ART|ALT)\((\w+), (\w+), (\d+), (\d+)\)$'){throw "Invalid mapping $line"}
        $target=$Matches[1];$name=$Matches[2];$w=[int]$Matches[3];$h=[int]$Matches[4]
        if($target -eq 'PauseIdle'){
            foreach($image in $images.Values){$image.Dispose()}
            $images=@{}
            $set=Read-PS3Sprites "$source/spr_gam_win.farc" gam_win
        }
        $a=$set.Sprites | Where-Object Name -eq $name
        if(!$a){throw "Missing $name"}
        $i=$a.TextureIndex
        if(!$images.ContainsKey($i)){
            $images[$i]=[MikuMikuLibrary.Textures.Processing.TextureDecoder]::DecodeToBitmap($set.TextureSet.Textures[$i])
            $images[$i].RotateFlip([Drawing.RotateFlipType]::RotateNoneFlipY)
        }
        if($x+$w+4 -gt $atlas.Width){$x=4;$y+=$row+8;$row=0}
        if($y+$h+4 -gt $atlas.Height){throw 'HUD atlas full'}
        $scale=[Math]::Min($w/$a.Width,$h/$a.Height)
        $dw=[int]($a.Width*$scale);$dh=[int]($a.Height*$scale)
        $rect=[Drawing.Rectangle]::new(($x+($w-$dw)/2),($y+($h-$dh)/2),$dw,$dh)
        $bounds=[Drawing.Rectangle]::new($a.X,$a.Y,$a.Width,$a.Height)
        $cell=$images[$i].Clone($bounds,[Drawing.Imaging.PixelFormat]::Format32bppArgb)
        if($target -eq 'PauseWindow'){
            # Assemble GAM_WIN at its original width with space for two more rows.
            $g.InterpolationMode='NearestNeighbor'
            foreach($rowKey in 'T','C','B'){
                foreach($colKey in 'L','C','R'){
                    $part=$set.Sprites|Where-Object Name -eq "GAM_$colKey$rowKey"
                    if(!$part -or $part.TextureIndex -ne $i){throw "Unexpected pause panel texture"}
                    $px=@{L=0;C=22;R=322}[$colKey];$py=@{T=0;C=34;B=308}[$rowKey]
                    $pw=if($colKey -eq 'C'){300}else{22}
                    $ph=if($rowKey -eq 'C'){274}else{34}
                    $g.DrawImage($images[$i],[Drawing.Rectangle]::new(($x+$px),($y+$py),$pw,$ph),$part.X,$part.Y,$part.Width,$part.Height,[Drawing.GraphicsUnit]::Pixel)
                }
            }
            $g.InterpolationMode='HighQualityBicubic'
        }elseif($target -eq 'GradeTrack'){
            # Join the original slanted ends to the matching strip before
            # scaling so no transparent atlas margin appears at either seam.
            $strip=$dst.Sprites | Where-Object Name -eq 'SPR_DFS_HUD_FRM_RANK02'
            if(!$strip -or ($w-2*$cell.Width)%$strip.Width){throw 'Invalid grade track layout'}
            $tile=$atlas.Clone([Drawing.Rectangle]::new($strip.X,$strip.Y,$strip.Width,$h),$atlas.PixelFormat)
            $g.DrawImageUnscaled($cell,$x,$y)
            for($u=$cell.Width;$u -lt $w-$cell.Width;$u+=$tile.Width){
                $g.DrawImageUnscaled($tile,($x+$u),$y)
            }
            $tile.Dispose()
            $cell.RotateFlip([Drawing.RotateFlipType]::Rotate180FlipNone)
            $g.DrawImageUnscaled($cell,($x+$w-$cell.Width),$y)
        }elseif($target -match '^Ring(\d+)$'){
            $level=[int]$Matches[1]
            # Bake the PS3 gauge layers relative to (74,653). The rectangular
            # chip acts as a rotated alpha matte. Full-life glow is animated in-game.
            $clipName='gauge{0:d2}' -f $level
            $layers=($gaugeRoot.Layers|Where-Object Name -eq $clipName).Item.Layers
            if(!$layers){throw "Missing $clipName"}
            for($k=$layers.Count-1;$k -ge 0;$k--){
                $layer=$layers[$k]
                if($layer.Item.Sources[0].Name -ne "GAM_CMN_$name"){continue}
                $v=$layer.Video
                if($v.TransferMode.TrackMatte -eq 'Alpha'){
                    $mask=$layers[$k-1].Video
                    $matrix=[Drawing.Drawing2D.Matrix]::new()
                    $matrix.Translate(($x-14+$mask.PositionX.Keys[0].Value),($y-593+$mask.PositionY.Keys[0].Value))
                    $matrix.Rotate($mask.Rotation.Keys[0].Value)
                    $matrix.Scale($mask.ScaleX.Keys[0].Value,$mask.ScaleY.Keys[0].Value)
                    $path=[Drawing.Drawing2D.GraphicsPath]::new()
                    $path.AddRectangle([Drawing.RectangleF]::new((-$mask.AnchorX.Keys[0].Value),(-$mask.AnchorY.Keys[0].Value),10,10))
                    $path.Transform($matrix)
                    $g.SetClip($path)
                    $path.Dispose();$matrix.Dispose()
                }
                $left=$x-14+$v.PositionX.Keys[0].Value-$v.AnchorX.Keys[0].Value
                if($v.ScaleX.Keys[0].Value -lt 0){
                    $cell.RotateFlip([Drawing.RotateFlipType]::RotateNoneFlipX)
                    $left=$x-14+$v.PositionX.Keys[0].Value+$v.AnchorX.Keys[0].Value-$cell.Width
                }
                $g.DrawImageUnscaled($cell,[int]$left,[int]($y-593+$v.PositionY.Keys[0].Value-$v.AnchorY.Keys[0].Value))
                $g.ResetClip()
            }
        }elseif($name -in 'VALU_SAFE','VALU_SAD','VALU_WORST'){
            # Baselines and per-letter boundaries on the PS3 sheet. Match
            # MM+ ink height uniformly and distribute the extra tracking.
            $cuts=switch($name){
                VALU_SAD {0,23,46,70}
                VALU_SAFE {0,23,46,67,88}
                VALU_WORST {1,24,52,72,94,115}
            }
            $height=if($h -eq 54){53}elseif($h -eq 38){37}else{$h}
            $ink=29
            $ratio=$height/$ink
            $padding=if($target -eq 'VALU_SAFE'){1}else{2}
            $gap=($w-$padding-($cuts[-1]-$cuts[0])*$ratio)/($cuts.Count-2)
            # Align visible edges with the MM+ origin during native hit animations.
            $dx=if($target -eq 'VALU_SAD'){-1}else{0}
            $dy=0
            $g.SetClip([Drawing.Rectangle]::new($x,$y,$w,$h))
            for($j=0;$j -lt $cuts.Count-1;$j++){
                $width=$cuts[$j+1]-$cuts[$j]
                $left=$x+[Math]::Floor($padding/2)+($cuts[$j]-$cuts[0])*$ratio+$j*$gap
                $letter=$cell.Clone([Drawing.Rectangle]::new($cuts[$j],0,$width,$ink),$cell.PixelFormat)
                $g.DrawImage($letter,[Drawing.Rectangle]::new(($left+$dx),($y+$dy),($width*$ratio),$height),0,0,$width,$ink,[Drawing.GraphicsUnit]::Pixel)
                $letter.Dispose()
            }
            $g.ResetClip()
        }elseif($target -like 'SCORE_NUM_*'){
            $g.SetClip([Drawing.Rectangle]::new($x,$y,$w,$h))
            $g.DrawImage($cell,[Drawing.Rectangle]::new(($x+6),($y-3),40,61),0,0,26,40,[Drawing.GraphicsUnit]::Pixel)
            $g.ResetClip()
        }elseif($w -eq $cell.Width -and $h -eq $cell.Height){
            $g.DrawImageUnscaled($cell,$x,$y)
        }else{
            $g.DrawImage($cell,$rect,0,0,$cell.Width,$cell.Height,[Drawing.GraphicsUnit]::Pixel)
        }
        # Keep the thin frame strips opaque at the sampling boundary.
        if($target -match '^(FRM_TOP02|FRM_RANK02|RANK_BAR_)'){
            for($yy=$y;$yy -lt $y+$h;$yy++){
                $atlas.SetPixel(($x-1),$yy,$atlas.GetPixel($x,$yy))
                $atlas.SetPixel(($x+$w),$yy,$atlas.GetPixel(($x+$w-1),$yy))
            }
        }
        if($target -like 'FRM_BTM01*'){
            # The item tray hosts the New Classics percentage.
            for($yy=20;$yy -lt 31;$yy++){
                for($xx=1134;$xx -lt 1263;$xx++){
                    $atlas.SetPixel(($x+$xx),($y+$yy),$cell.GetPixel(1129,$yy))
                }
            }
        }
        $cell.Dispose()
        $sprite=[MikuMikuLibrary.Sprites.Sprite]::new()
        $sprite.Name="SPR_DFS_HUD_$target"
        $sprite.ResolutionMode=[MikuMikuLibrary.Sprites.ResolutionMode]::HDTV1080
        $sprite.X=$x;$sprite.Y=$y;$sprite.Width=$w;$sprite.Height=$h
        $sprite.RectangleBegin=[Numerics.Vector2]::new(($x/$atlas.Width),($y/$atlas.Height))
        $sprite.RectangleEnd=[Numerics.Vector2]::new((($x+$w)/$atlas.Width),(($y+$h)/$atlas.Height))
        $info=[MikuMikuLibrary.Databases.SpriteInfo]::new()
        $info.Index=$dst.Sprites.Count;$info.Id=$entry.Id+1+$info.Index
        $info.Name=$sprite.Name
        $entry.Sprites.Add($info);$dst.Sprites.Add($sprite)
        $x+=$w+8;$row=[Math]::Max($h,$row)
    }
    $g.Dispose()
    foreach($image in $images.Values){$image.Dispose()}
    $atlas.RotateFlip([Drawing.RotateFlipType]::RotateNoneFlipY)
    $dst.TextureSet.Textures.Add([MikuMikuLibrary.Textures.Processing.TextureEncoder]::EncodeFromBitmap($atlas,[MikuMikuLibrary.Textures.TextureFormat]::RGBA8,$false))
    $atlas.Dispose()
    $data=[IO.MemoryStream]::new()
    $archive=[MikuMikuLibrary.Archives.FarcArchive]::new()
    try{
        $dst.Save($data,$true);$data.Position=0
        $archive.IsCompressed=$true
        $archive.Add($entry.FileName,$data,$true,[MikuMikuLibrary.Archives.ConflictPolicy]::RaiseError)
        $archive.Save((Join-Path $fullOutput.FullName 'spr_dfs_hud.farc'))
        $db.SpriteSets.Add($entry)
    }finally{$archive.Dispose();$data.Dispose()}
    "Gameplay sprites: $($entry.Sprites.Count)"
}

