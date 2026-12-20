@echo off
call "%VSDEVCMD%" -arch=amd64 -host_arch=amd64 >nul
echo == rc ==
rc /nologo /fo app.res launcher.rc
if errorlevel 1 exit /b 2
echo == cl ==
cl /nologo /O2 /MT /DUNICODE /D_UNICODE wvapp.c app.res /link /SUBSYSTEM:WINDOWS /OUT:GymFit.exe user32.lib ole32.lib oleaut32.lib shell32.lib advapi32.lib gdi32.lib WebView2LoaderStatic.lib
if errorlevel 1 exit /b 3
echo == built ==
dir GymFit.exe
