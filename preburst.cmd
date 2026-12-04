@echo off
rem preburst.cmd: runs preburst, pre:burst's short commands, on Windows: .\preburst build (docs/development.md).
setlocal
set "PREBURST_PYTHON=python"
where py >/dev/null 2>&1 && set "PREBURST_PYTHON=py -3"
%PREBURST_PYTHON% "%~dp0preburst" %*
exit /b %ERRORLEVEL%
