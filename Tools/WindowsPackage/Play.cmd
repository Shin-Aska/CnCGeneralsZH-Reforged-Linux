@echo off
pushd "%~dp0" || exit /b 1
"generals.exe" -standalone %*
set "game_status=%errorlevel%"
popd
exit /b %game_status%
