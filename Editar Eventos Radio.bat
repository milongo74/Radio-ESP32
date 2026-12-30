@echo off
cd /d "%~dp0"
python scripts\daily_editor.py
if errorlevel 1 pause
