@echo off
where py >nul 2>&1
if errorlevel 1 goto direct
py -3 "%~dp0serve.py" --open
goto done
:direct
python "%~dp0serve.py" --open
:done
set "result=%errorlevel%"
if "%result%"=="0" exit /b 0
echo(
echo Prefab Builder could not start. Review the error above.
pause
exit /b %result%
