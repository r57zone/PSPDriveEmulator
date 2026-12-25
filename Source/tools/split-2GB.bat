@echo off
rem Drag an .iso onto this file to split it into 2000 MiB parts
"%~dp0isosplit.exe" "%~1" 2000
pause
