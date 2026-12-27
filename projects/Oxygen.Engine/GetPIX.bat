@echo off
setlocal
set SCRIPT_DIR=%~dp0
pwsh -ExecutionPolicy Bypass -File "%SCRIPT_DIR%GetPIX.ps1" %*
endlocal
