@echo off
setlocal
set SCRIPT_DIR=%~dp0
pwsh -ExecutionPolicy Bypass -File "%SCRIPT_DIR%GetRenderDoc.ps1" %*
endlocal
