# Compile the Config Tool's original vector mark to a multi-size Windows icon.
$ErrorActionPreference='Stop'
Add-Type -AssemblyName PresentationCore,WindowsBase
$html=Get-Content -Raw -Encoding UTF8 (Join-Path $PSScriptRoot '..\ui\index.html')
$css=Get-Content -Raw -Encoding UTF8 (Join-Path $PSScriptRoot '..\ui\style.css')
[xml]$logo=[regex]::Match($html,'<svg .*?</svg>').Value
$convert=[Windows.Media.BrushConverter]::new()
$mint=$convert.ConvertFromString([regex]::Match($css,'--mint:(#[a-fA-F0-9]{6})').Groups[1].Value)
$dark=$convert.ConvertFromString('#0E161C')
$shape=[Windows.Media.Geometry]::Parse($logo.svg.path.d)
$center=[Windows.Point]::new([double]$logo.svg.circle.cx,[double]$logo.svg.circle.cy)
$radius=[double]$logo.svg.circle.r
$sizes=@(16,20,24,28,32,40,48,64,96,128,256)
$ico=[IO.MemoryStream]::new()
$writer=[IO.BinaryWriter]::new($ico)
$writer.Write([uint16]0)
$writer.Write([uint16]1)
$writer.Write([uint16]$sizes.Count)
$frames=@()
$offset=6+16*$sizes.Count
foreach($size in $sizes){
  $visual=[Windows.Media.DrawingVisual]::new()
  $context=$visual.RenderOpen()
  $context.PushTransform([Windows.Media.ScaleTransform]::new($size/48,$size/48))
  $context.DrawRoundedRectangle($dark,$null,[Windows.Rect]::new(0,0,48,48),5,5)
  $context.PushTransform([Windows.Media.TranslateTransform]::new(4,4))
  $weight=[double]$logo.svg.'stroke-width'
  if($size -le 24){$weight=3.1}
  $pen=[Windows.Media.Pen]::new($mint,$weight)
  $context.DrawGeometry($null,$pen,$shape)
  $context.DrawEllipse($mint,$pen,$center,$radius,$radius)
  $context.Pop()
  $context.Pop()
  $context.Close()
  $image=[Windows.Media.Imaging.RenderTargetBitmap]::new($size,$size,96,96,[Windows.Media.PixelFormats]::Pbgra32)
  $image.Render($visual)
  $encoder=[Windows.Media.Imaging.PngBitmapEncoder]::new()
  $encoder.Frames.Add([Windows.Media.Imaging.BitmapFrame]::Create($image))
  $stream=[IO.MemoryStream]::new()
  $encoder.Save($stream)
  $bytes=$stream.ToArray()
  $frames+=,$bytes
  $writer.Write([byte]($size%256))
  $writer.Write([byte]($size%256))
  $writer.Write([uint16]0)
  $writer.Write([uint16]1)
  $writer.Write([uint16]32)
  $writer.Write([uint32]$bytes.Length)
  $writer.Write([uint32]$offset)
  $offset+=$bytes.Length
  $stream.Dispose()
}
foreach($frame in $frames){$writer.Write([byte[]]$frame)}
[IO.File]::WriteAllBytes((Join-Path $PSScriptRoot 'FirstPersonView.ico'),$ico.ToArray())
$writer.Dispose()
$ico.Dispose()
