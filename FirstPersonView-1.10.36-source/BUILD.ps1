param([ValidateSet("Release","Debug")][string]$Configuration="Release",[string]$GameExe,[switch]$SkipPackage)
$arguments=@("-Configuration",$Configuration)
if($GameExe){$arguments+=@("-GameExe",$GameExe)}
if($SkipPackage){$arguments+="-SkipPackage"}
& (Join-Path $PSScriptRoot 'BUILD.bat') @arguments
exit $LASTEXITCODE
