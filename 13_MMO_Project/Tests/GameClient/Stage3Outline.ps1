param([Parameter(Mandatory)][string]$Directory)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$report = Get-Content -Raw -LiteralPath (Join-Path $Directory 'observations.json') | ConvertFrom-Json
$states = @('baseline', 'outline-a', 'outline-b')
$entities = @('99', '88')
$sheet = [Drawing.Bitmap]::new(540, 540)
$graphics = [Drawing.Graphics]::FromImage($sheet)
$graphics.Clear([Drawing.Color]::Black)
$graphics.InterpolationMode = [Drawing.Drawing2D.InterpolationMode]::NearestNeighbor
$graphics.PixelOffsetMode = [Drawing.Drawing2D.PixelOffsetMode]::Half
$counts = @{}
try {
    for ($row = 0; $row -lt $states.Count; $row++) {
        $name = $states[$row]
        $sample = $report.frames.$name
        $image = [Drawing.Bitmap]::new((Join-Path $Directory $sample.image))
        try {
            for ($col = 0; $col -lt $entities.Count; $col++) {
                $id = $entities[$col]
                $r = $sample.actors.$id.rect
                $x = $r[0] - 4
                $y = $r[1] - 4
                $w = $r[2] - $x + 5
                $h = $r[3] - $y + 5
                $count = 0
                for ($py = $y; $py -lt $y + $h; ++$py) {
                    for ($px = $x; $px -lt $x + $w; ++$px) {
                        $c = $image.GetPixel($px, $py)
                        if ($c.R -ge 220 -and $c.G -ge 120 -and $c.G -lt 220 -and $c.B -lt 115) {
                            ++$count
                        }
                    }
                }
                $counts["$name/$id"] = $count
                $graphics.DrawString("$name   ID $id   pixels $count", [Drawing.SystemFonts]::CaptionFont,
                    [Drawing.Brushes]::White, $col * 270, $row * 180)
                $scale = [Math]::Min(265 / $w, 150 / $h)
                $dst = [Drawing.Rectangle]::new($col * 270, $row * 180 + 25, $w * $scale, $h * $scale)
                $graphics.DrawImage($image, $dst, $x, $y, $w, $h, [Drawing.GraphicsUnit]::Pixel)
            }
        } finally { $image.Dispose() }
    }
    $sheet.Save((Join-Path $Directory 'outline-comparison.png'), [Drawing.Imaging.ImageFormat]::Png)
    $counts | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $Directory 'outline-counts.json')
    foreach ($id in $entities) {
        $on = if ($id -eq '99') { 'outline-a' } else { 'outline-b' }
        $off = if ($id -eq '99') { 'outline-b' } else { 'outline-a' }
        $baseline = $counts["baseline/$id"]
        $inactive = $counts["$off/$id"]
        $active = $counts["$on/$id"]
        if ($active - [Math]::Max($inactive, $baseline) -lt 15 -or [Math]::Abs($inactive - $baseline) -gt 8) {
            throw "ID $id outline pixels: baseline=$baseline active=$active inactive=$inactive"
        }
    }
} finally {
    $graphics.Dispose()
    $sheet.Dispose()
}
