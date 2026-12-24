@echo off
setlocal EnableExtensions DisableDelayedExpansion
chcp 65001 >nul
pushd "%~dp0" || exit /b 1
title SaveEditHub - CIA Builder
if not exist "tools\build_windows.py" (
  echo [ERROR] ZIP全体を展開してから、フォルダ内のBATを起動してください。
  set "rc=1"
  goto finish
)
py -3 -c "import sys; sys.exit(sys.version_info[:2] < (3,9))" >nul 2>&1
if not errorlevel 1 (
  py -3 -X utf8 "tools\build_windows.py" %*
  goto result
)
python -c "import sys; sys.exit(sys.version_info[:2] < (3,9))" >nul 2>&1
if not errorlevel 1 (
  python -X utf8 "tools\build_windows.py" %*
  goto result
)
echo [ERROR] Python 3.9 以上をインストールしてください。
echo https://www.python.org/downloads/windows/
set "rc=1"
goto finish
:result
set "rc=%errorlevel%"
:finish
popd
if /i not "%~1"=="--no-pause" if /i not "%~2"=="--no-pause" pause
exit /b %rc%
