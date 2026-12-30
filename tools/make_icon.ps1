# Draws res/app.ico: a rounded olive square with a tick. Only needed when the icon changes.
Add-Type -AssemblyName System.Drawing
$pngs = foreach ($s in 16, 20, 24, 32, 48, 64, 256) {
    $bmp = New-Object Drawing.Bitmap $s, $s
    $g = [Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = 'AntiAlias'
    $r = [float]($s * 0.44); $m = [float]($s * 0.03); $e = [float]($s - $m - $r)
    $p = New-Object Drawing.Drawing2D.GraphicsPath
    $p.AddArc($m, $m, $r, $r, 180, 90); $p.AddArc($e, $m, $r, $r, 270, 90)
    $p.AddArc($e, $e, $r, $r, 0, 90); $p.AddArc($m, $e, $r, $r, 90, 90); $p.CloseFigure()
    $g.FillPath((New-Object Drawing.SolidBrush ([Drawing.Color]::FromArgb(0x55, 0x66, 0x3f))), $p)
    $pen = New-Object Drawing.Pen ([Drawing.Color]::White), ([float]($s * 0.11))
    $pen.StartCap = $pen.EndCap = 'Round'; $pen.LineJoin = 'Round'
    $g.DrawLines($pen, [Drawing.PointF[]]@(
        (New-Object Drawing.PointF ($s * 0.27), ($s * 0.53)),
        (New-Object Drawing.PointF ($s * 0.43), ($s * 0.69)),
        (New-Object Drawing.PointF ($s * 0.74), ($s * 0.33))))
    $ms = New-Object IO.MemoryStream
    $bmp.Save($ms, [Drawing.Imaging.ImageFormat]::Png)
    , @($s, $ms.ToArray())
}
$w = New-Object IO.BinaryWriter ([IO.File]::Create("$PSScriptRoot\..\res\app.ico"))
$w.Write([uint16]0); $w.Write([uint16]1); $w.Write([uint16]$pngs.Count)
$offset = 6 + 16 * $pngs.Count
foreach ($p in $pngs) {
    $w.Write([byte]($p[0] % 256)); $w.Write([byte]($p[0] % 256)); $w.Write([uint16]0)
    $w.Write([uint16]1); $w.Write([uint16]32); $w.Write([uint32]$p[1].Length); $w.Write([uint32]$offset)
    $offset += $p[1].Length
}
foreach ($p in $pngs) { $w.Write([byte[]]$p[1]) }
$w.Close()
