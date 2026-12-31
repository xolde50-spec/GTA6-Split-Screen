@echo off
title GTA 6 Split Screen, xolde
if not exist "%~dp0fichiers\installer.ps1" goto zip
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0fichiers\installer.ps1" -Desinstaller %*
echo.
pause
exit /b
:zip
echo.
echo   The zip is not extracted. Right-click it, choose "Extract All", then try again.
echo   Le zip n'est pas extrait. Clic droit dessus, "Extraire tout", puis recommence.
echo.
pause
