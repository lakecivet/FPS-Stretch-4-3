@echo off
rem Force STRETCH mode (custom resolution set in display.cfg)
chcp 65001 >nul
cd /d "%~dp0"
"%~dp0DisplaySwitchCLI.exe" stretch
set RC=%ERRORLEVEL%
if not "%RC%"=="0" ( echo. & echo [!] exit code %RC% & pause )
