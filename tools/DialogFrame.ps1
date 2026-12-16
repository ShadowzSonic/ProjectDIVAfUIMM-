# Bake the dialog once so translucent slices never overlap at corners.
& {
    $dialog = [Drawing.Bitmap]::new(656,514)
    $g = [Drawing.Graphics]::FromImage($dialog)
    $g.SmoothingMode = 'AntiAlias'
    $path = [Drawing.Drawing2D.GraphicsPath]::new()
    $path.AddLine(34,4,630,4)
    $path.AddBezier(630,4,646,4,652,10,652,26)
    $path.AddLine(652,26,652,449)
    $path.AddLine(652,449,644,482)
    $path.AddBezier(644,482,639,502,633,510,615,510)
    $path.AddLine(615,510,25,510)
    $path.AddBezier(25,510,11,510,4,502,4,490)
    $path.AddLine(4,490,4,64)
    $path.AddLine(4,64,13,28)
    $path.AddBezier(13,28,17,12,22,4,34,4)
    $path.CloseFigure()
    $fill = [Drawing.SolidBrush]::new([Drawing.Color]::FromArgb(234,15,16,19))
    $g.FillPath($fill,$path)
    $fill.Dispose()
    foreach($stroke in @(@(0,6,'#353436'),@(1,2,'#939598'),@(5,3,'#17191b'),@(9,1.6,'#4dacac'))){
        $d = $stroke[0]
        $g.ResetTransform()
        $g.TranslateTransform($d,$d)
        $g.ScaleTransform((656-2*$d)/656,(514-2*$d)/514)
        $pen = [Drawing.Pen]::new([Drawing.ColorTranslator]::FromHtml($stroke[2]),$stroke[1])
        $g.DrawPath($pen,$path)
        $pen.Dispose()
    }
    $g.ResetTransform()
    $accent=[Drawing.SolidBrush]::new([Drawing.Color]::FromArgb(180,45,180,187))
    foreach($turn in 0,1){
        if($turn){$g.TranslateTransform(656,514);$g.RotateTransform(180)}
        $g.FillPolygon($accent,[Drawing.Point[]]@([Drawing.Point]::new(630,19),[Drawing.Point]::new(637,26),[Drawing.Point]::new(626,30)))
        for($i=34;$i -lt 68;$i+=4){$g.FillRectangle($accent,634,$i,4,1)}
    }
    $accent.Dispose()
    $path.Dispose()
    $g.Dispose()
    $role = $items | Where-Object Role -eq 'DialogTop'
    $images['dialogFrame']=$dialog
    $role.SourceBitmap=$dialog
    $role.SourceX=$role.SourceY=0
    $role.Width=656
    $role.Height=514
}
