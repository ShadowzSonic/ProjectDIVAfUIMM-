param(
    [Parameter(Mandatory)][string]$Disc,
    [Parameter(Mandatory)][string]$MikuMikuLibrary,
    [Parameter(Mandatory)][string]$Output
)

$ErrorActionPreference = 'Stop'
[void][Reflection.Assembly]::LoadFrom((Resolve-Path -LiteralPath $MikuMikuLibrary).Path)

function Sample-Curve($Curve, [double]$Time, [double]$Default = 0) {
    $keys = $Curve.Keys
    if ($keys.Count -eq 0) { return $Default }
    if ($Time -le $keys[0].Frame) { return $keys[0].Value }
    if ($Time -ge $keys[-1].Frame) { return $keys[-1].Value }
    $i = 1
    while ($keys[$i].Frame -lt $Time) { $i++ }
    $a = $keys[$i - 1]
    $b = $keys[$i]
    $length = $b.Frame - $a.Frame
    $t = ($Time - $a.Frame) / $length
    $tt = $t * $t
    $ttt = $tt * $t
    (2 * $ttt - 3 * $tt + 1) * $a.Value + ($ttt - 2 * $tt + $t) * $length * $a.Tangent +
        (-2 * $ttt + 3 * $tt) * $b.Value + ($ttt - $tt) * $length * $b.Tangent
}

function Write-FrameDraw($Composition, [double]$Frame, [Numerics.Matrix3x2]$Parent, [double]$ParentAlpha) {
    $layers = $Composition.Layers
    for ($i = $layers.Count - 1; $i -ge 0; $i--) {
        $layer = $layers[$i]
        if ($Frame -lt $layer.StartTime -or $Frame -ge $layer.EndTime -or !$layer.Video) { continue }
        if ($layer.Parent) { throw "Unexpected parent on $($layer.Name)" }
        $v = $layer.Video
        $sx = Sample-Curve $v.ScaleX $Frame 1
        $sy = Sample-Curve $v.ScaleY $Frame 1
        $opacity = (Sample-Curve $v.Opacity $Frame 1) * $ParentAlpha
        if ($opacity -lt (1 / 255) -or [Math]::Abs($sx * $sy) -lt 0.00001) { continue }
        $x = Sample-Curve $v.PositionX $Frame
        $y = Sample-Curve $v.PositionY $Frame
        $ax = Sample-Curve $v.AnchorX $Frame
        $ay = Sample-Curve $v.AnchorY $Frame
        # The PS3 AET stores degrees. Matrix3x2 and the PC sprite renderer use radians.
        $angle = (Sample-Curve $v.Rotation $Frame) * [Math]::PI / 180
        $local = [Numerics.Matrix3x2]::CreateTranslation(-$ax, -$ay) *
            [Numerics.Matrix3x2]::CreateScale($sx, $sy) *
            [Numerics.Matrix3x2]::CreateRotation($angle) *
            [Numerics.Matrix3x2]::CreateTranslation($x, $y) * $Parent
        if ($layer.Item -is [MikuMikuLibrary.Aets.Composition]) {
            Write-FrameDraw $layer.Item (($Frame - $layer.StartTime) * $layer.TimeScale + $layer.OffsetTime) $local $opacity
            continue
        }
        $source = $layer.Item.Sources[0].Name
        if (!$sprites.ContainsKey($source)) { throw "Unexpected grade animation sprite $source" }
        if ($v.TransferMode.BlendMode -notin 'Add','Normal') { throw "Unexpected blend mode on $source" }
        $center = [Numerics.Vector2]::Transform([Numerics.Vector2]::new(($layer.Item.Width / 2), ($layer.Item.Height / 2)), $local)
        $width = [Math]::Sqrt($local.M11 * $local.M11 + $local.M12 * $local.M12) * $layer.Item.Width
        $height = [Math]::Sqrt($local.M21 * $local.M21 + $local.M22 * $local.M22) * $layer.Item.Height
        if ($local.GetDeterminant() -lt 0) { $height = -$height }
        $rotation = [Math]::Atan2($local.M12, $local.M11)
        $values = @(($center.X - 758), ($center.Y - 306), $width, $height, $rotation)
        $numbers = ($values | ForEach-Object { ([double]$_).ToString('0.00000', [Globalization.CultureInfo]::InvariantCulture) + 'f' }) -join ', '
        $alpha = [int][Math]::Round([Math]::Clamp($opacity, 0.0, 1.0) * 255)
        $blend = if ($v.TransferMode.BlendMode -eq 'Add') { 'true' } else { 'false' }
        "    {FArt::$($sprites[$source]), $numbers, $alpha, $blend},"
    }
}

$sprites = @{
    SEL_PV_RANK_G_TXT = 'Great'
    SEL_PV_RANK_E_TXT = 'Excellent'
    SEL_PV_RANK_P_TXT = 'Perfect'
    SEL_PV_EFF_PTCL_02 = 'RankStreak'
    SEL_PV_EFF_PTCL_03 = 'RankSparkle'
}
$source = Join-Path (Resolve-Path -LiteralPath $Disc).Path 'PS3_GAME/USRDIR/rom/2d/aet_sel_pv.bin'
$archive = [MikuMikuLibrary.Aets.AetSet]::new()
$archive.Load($source)
$scene = $archive.Scenes.Where({ $_.Name -ceq 'MAIN' })[0]
if ($scene.FrameRate -ne 60) { throw 'Unexpected PS3 menu animation frame rate.' }
$root = $scene.Compositions[-1]
$result = [Collections.Generic.List[string]]::new()
$result.Add('// Generated from the PS3 Song Select AET. Rebuild with tools/Import-PS3Grades.ps1.')
foreach ($grade in 'great','excellent','perfect') {
    $name = "${grade}Loop"
    $clip = $root.Layers.Where({ $_.Name -ceq "value_${grade}_loop" })[0]
    if (!$clip -or $clip.StartTime -ne 0 -or $clip.EndTime -ne 60) {
        throw "Unexpected timing for PS3 Song Select clip $name"
    }
    $frames = [Collections.Generic.List[string]]::new()
    $draws = [Collections.Generic.List[string]]::new()
    for ($frame = 0; $frame -lt $clip.EndTime; $frame++) {
        $sample = @(Write-FrameDraw $clip.Item $frame ([Numerics.Matrix3x2]::Identity) 1)
        $frames.Add("    {$($draws.Count), $($sample.Count)},")
        $draws.AddRange([string[]]$sample)
    }
    if ($draws.Count -eq 0) { throw "Empty PS3 animation $name" }
    $result.Add("constexpr RankDraw ${name}Draws[] = {")
    $result.AddRange($draws)
    $result.Add('};')
    $result.Add("constexpr RankFrame ${name}Frames[] = {")
    $result.AddRange($frames)
    $result.Add('};')
    $result.Add("constexpr RankClip $name{${name}Draws, ${name}Frames};")
}
[IO.File]::WriteAllLines($Output, $result)
"Imported the original Great, Excellent and Perfect hover loops from the PS3 Song Select AET."
