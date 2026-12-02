@echo off
where py >nul 2>&1
if errorlevel 1 goto direct
py -3 "%~dp0serve.py" --open
exit /b %errorlevel%
:direct
python "%~dp0serve.py" --open
