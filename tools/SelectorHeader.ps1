# Stretch the middle texels of the two narrow PS3 fills, keeping the end cap
# at its original width. Assemble before sampling so the join has no alpha gap.
& {
    $bar=$items | Where-Object Role -eq Header
    $red=$items | Where-Object Role -eq HeaderRed
    $tip=$items | Where-Object Role -eq HeaderTip
    $result=[Drawing.Bitmap]::new(960,46)
    $g=[Drawing.Graphics]::FromImage($result)
    $g.InterpolationMode='NearestNeighbor'
    $g.PixelOffsetMode='Half'
    $g.DrawImage($bar.SourceBitmap,[Drawing.Rectangle]::new(0,0,960,46),($bar.SourceX+5),$bar.SourceY,1,48,[Drawing.GraphicsUnit]::Pixel)
    $g.DrawImage($red.SourceBitmap,[Drawing.Rectangle]::new(0,0,270,46),($red.SourceX+5),$red.SourceY,1,46,[Drawing.GraphicsUnit]::Pixel)
    $g.DrawImage($tip.SourceBitmap,[Drawing.Rectangle]::new(270,0,28,46),$tip.SourceX,$tip.SourceY,28,46,[Drawing.GraphicsUnit]::Pixel)
    $g.Dispose()
    $images['selectorHeader']=$result
    $bar.SourceBitmap=$result
    $bar.SourceX=$bar.SourceY=0
    $bar.Width=960
    $bar.Height=46
}
