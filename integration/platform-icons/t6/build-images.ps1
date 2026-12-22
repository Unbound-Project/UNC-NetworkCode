param([Parameter(Mandatory)][string]$OutputDir)
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing
$dest = [IO.Directory]::CreateDirectory($OutputDir).FullName
foreach ($file in Get-ChildItem "$PSScriptRoot/../png" -Filter "unc_*.png") {
    $src = [Drawing.Bitmap]::new($file.FullName)
    $img = [Drawing.Bitmap]::new(64,64)
    $graphics = [Drawing.Graphics]::FromImage($img)
    $graphics.InterpolationMode = [Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $graphics.PixelOffsetMode = [Drawing.Drawing2D.PixelOffsetMode]::Half
    $graphics.DrawImage($src,0,0,64,64)
    $graphics.Dispose()
    $src.Dispose()
    # T6 IWi 27, RGBA bitmap, non-streaming, one level. The font entry restores the aspect ratio.
    $bytes = [byte[]]::new(64 + 64*64*4)
    ([byte[]](73,87,105,27,1,195,64,0,64,0,1,0)).CopyTo($bytes,0)
    for ($p=32;$p -lt 64;$p+=4) { [BitConverter]::GetBytes([int]$bytes.Length).CopyTo($bytes,$p) }
    $p=64
    for($y=0;$y -lt 64;$y++) {
        for($x=0;$x -lt 64;$x++) {
            $bytes[$p++] = 255
            $bytes[$p++] = 255
            $bytes[$p++] = 255
            $bytes[$p++] = $img.GetPixel($x,$y).A
        }
    }
    $img.Dispose()
    [IO.File]::WriteAllBytes("$dest/menu_$($file.BaseName).iwi",$bytes)
}
