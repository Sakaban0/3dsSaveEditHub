# Render the home icon and banner from the project mark. Windows PowerShell 5.1+.
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Drawing
$assets=Join-Path $PSScriptRoot '../assets'
$mark=[Drawing.Image]::FromFile((Resolve-Path "$assets/mark.png").Path)
try {
    foreach($banner in @($false,$true)){
        $w=if($banner){256}else{48}
        $h=if($banner){128}else{48}
        $bitmap=[Drawing.Bitmap]::new($w,$h)
        $g=[Drawing.Graphics]::FromImage($bitmap)
        $g.InterpolationMode='HighQualityBicubic'
        $g.PixelOffsetMode='HighQuality'
        $g.TextRenderingHint='AntiAliasGridFit'
        $g.Clear($mark.GetPixel(0,0))
        if($banner){
            $g.DrawImage($mark,5,27,74,74)
            $font=[Drawing.Font]::new('Segoe UI',25,[Drawing.FontStyle]::Bold,[Drawing.GraphicsUnit]::Pixel)
            $mint=[Drawing.SolidBrush]::new([Drawing.Color]::FromArgb(49,248,195))
            $g.DrawString('SaveEdit',$font,[Drawing.Brushes]::White,79,45)
            $width=$g.MeasureString('SaveEdit',$font,500,[Drawing.StringFormat]::GenericTypographic).Width
            $g.DrawString('Hub',$font,$mint,([float](79+$width)),[float]45)
            $font.Dispose()
            $mint.Dispose()
            $name='banner.png'
        }else{
            $g.DrawImage($mark,0,0,48,48)
            $name='icon.png'
        }
        $bitmap.Save((Join-Path $assets $name),[Drawing.Imaging.ImageFormat]::Png)
        $g.Dispose()
        $bitmap.Dispose()
    }
} finally {$mark.Dispose()}
