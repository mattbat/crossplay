@echo off
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0export-upstream-pr.ps1" %*
