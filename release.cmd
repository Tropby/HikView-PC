@echo off
rem Builds, tests and packs a release. See scripts\release.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\release.ps1" %*
if errorlevel 1 (echo. & echo FEHLER: Es wurde kein Release erstellt.)
if "%~1"=="" pause
