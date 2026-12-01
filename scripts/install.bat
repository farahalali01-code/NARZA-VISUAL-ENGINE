@echo off
rem Copies NARZA.asi and the NARZA folder next to GTA5_Enhanced.exe. Usage: install.bat "C:\GAMES\GTAVEnhanced"
if "%~1"=="" (echo Usage: install.bat "path\to\GTAVEnhanced" & exit /b 1)
if not exist "%~1\GTA5_Enhanced.exe" (echo GTA5_Enhanced.exe not found in "%~1" & exit /b 1)
copy /Y "%~dp0..\NARZA.asi" "%~1\" || exit /b 1
xcopy /E /I /Y "%~dp0..\NARZA" "%~1\NARZA" || exit /b 1
echo Installed. Existing game files were not modified.
