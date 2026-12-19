@echo off
setlocal
cd /d "%~dp0"
node tools\build.mjs %*
exit /b %errorlevel%
