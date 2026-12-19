$ErrorActionPreference='Stop'
Push-Location (Resolve-Path "$PSScriptRoot\..\..")
try {
  $build='build\config-win'
  New-Item -ItemType Directory -Force -Path $build | Out-Null
  if (!(Test-Path "$build\webview2.zip")) {
    Invoke-WebRequest 'https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/1.0.3537.50/microsoft.web.webview2.1.0.3537.50.nupkg' -OutFile "$build\webview2.zip"
  }
  if ((Get-FileHash "$build\webview2.zip").Hash -ne '5EA526BBD728ADDA0DA4D31219267E96460494A427E4894C4E09D9F320F4B9AA') {throw 'WebView2 SDK mismatch'}
  Expand-Archive -LiteralPath "$build\webview2.zip" -DestinationPath "$build\sdk" -Force
  $finder=Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio\Installer\vswhere.exe'
  $vs=& $finder -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
  $cm=Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
  if (!(Test-Path $cm)) {$cm='cmake.exe'}
  node tools/generate.mjs
  if ($LASTEXITCODE) {throw 'generate failed'}
  node tests/config.mjs
  if ($LASTEXITCODE) {throw 'HTML tests failed'}
  & $cm -S tools/windows -B $build -A x64
  if ($LASTEXITCODE) {throw 'configure failed'}
  & $cm --build $build --config Release --clean-first
  if ($LASTEXITCODE) {throw 'Build failed'}
  & "$build\Release\configTests.exe"
  if ($LASTEXITCODE) {throw 'Windows tests failed'}
} finally {Pop-Location}
