@echo off
rem Back to DAILY mode (restore the baseline saved by "save")
chcp 65001 >nul
cd /d "%~dp0"
"%~dp0DisplaySwitchCLI.exe" daily
set RC=%ERRORLEVEL%
if not "%RC%"=="0" ( echo. & echo [!] exit code %RC% & pause )
