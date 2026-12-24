@echo off
rem The bridge between PB-X and Claude Code. Leave this window open.
cd /d "%~dp0"
python pbxclaude.py %*
pause
