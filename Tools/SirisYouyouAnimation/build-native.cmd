@echo off
setlocal
call "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64
if errorlevel 1 exit /b %errorlevel%
cd /d "%~dp0CUE4Parse\CUE4Parse-Natives"
if not exist bin\Release mkdir bin\Release
cl /nologo /O2 /EHsc /std:c++20 /MT /LD /DWIN_EXPORT /DWITH_ACL=1 /Icommon /IACL\external\acl\includes /IACL\external\acl\external\rtm\includes Features.cpp ACL\ACL.cpp /link /OUT:bin\Release\CUE4Parse-Natives.dll
if errorlevel 1 exit /b %errorlevel%
copy /y bin\Release\CUE4Parse-Natives.dll "%~dp0SnowbreakExport\bin\Release\net10.0\CUE4Parse-Natives.dll"
