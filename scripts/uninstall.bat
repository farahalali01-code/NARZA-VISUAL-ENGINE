@echo off
if "%~1"=="" (echo Usage: uninstall.bat "path\to\GTAVEnhanced" & exit /b 1)
del /Q "%~1\NARZA.asi" 2>nul
rmdir /S /Q "%~1\NARZA" 2>nul
echo NARZA removed.
