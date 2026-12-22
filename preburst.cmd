@echo off
rem preburst.cmd: runs preburst, pre:burst's short commands, on Windows: .\preburst build (docs/development.md).
setlocal
set "PREBURST_PYTHON="
if exist "C:\msys64\clang64\bin\python3.exe" set "PREBURST_PYTHON=C:\msys64\clang64\bin\python3.exe"
if not defined PREBURST_PYTHON (
    where py >nul 2>&1 && set "PREBURST_PYTHON=py -3"
)
if not defined PREBURST_PYTHON set "PREBURST_PYTHON=python"
%PREBURST_PYTHON% "%~dp0preburst" %*
exit /b %ERRORLEVEL%
