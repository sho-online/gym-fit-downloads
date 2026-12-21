@echo off
call "%VSDEVCMD%" -arch=amd64 -host_arch=amd64 >nul

echo == rc: shell ==
rc /nologo /fo shell.res launcher.rc
if errorlevel 1 exit /b 2
echo == cl: shell ==
cl /nologo /O2 /MT /utf-8 /DUNICODE /D_UNICODE wvapp.c shell.res /link /SUBSYSTEM:WINDOWS /OUT:GymFit.exe user32.lib ole32.lib oleaut32.lib shell32.lib advapi32.lib gdi32.lib WebView2LoaderStatic.lib
if errorlevel 1 exit /b 3

echo == cl: admin shell ==
cl /nologo /O2 /MT /utf-8 /DUNICODE /D_UNICODE /FIappcfg_admin.h wvapp.c shell.res /link /SUBSYSTEM:WINDOWS /OUT:GymFit-Admin-Portable.exe user32.lib ole32.lib oleaut32.lib shell32.lib advapi32.lib gdi32.lib WebView2LoaderStatic.lib
if errorlevel 1 exit /b 4

echo == rc: setup ==
rc /nologo /fo setup.res setup.rc
if errorlevel 1 exit /b 5
echo == cl: uninstall ==
cl /nologo /O2 /MT /utf-8 /DUNICODE /D_UNICODE uninstall.c setup.res /link /SUBSYSTEM:WINDOWS /OUT:Uninstall.exe user32.lib ole32.lib oleaut32.lib shell32.lib advapi32.lib
if errorlevel 1 exit /b 6

echo == blobs ==
powershell -NoProfile -ExecutionPolicy Bypass -File make-blob.ps1 GymFit.exe app_blob.c launcher
if errorlevel 1 exit /b 7
powershell -NoProfile -ExecutionPolicy Bypass -File make-blob.ps1 Uninstall.exe uninst_blob.c uninst
if errorlevel 1 exit /b 8

echo == cl: setup wizard ==
cl /nologo /O2 /MT /utf-8 /DUNICODE /D_UNICODE setup2.c app_blob.c uninst_blob.c setup.res /link /SUBSYSTEM:WINDOWS /OUT:GymFit-Setup.exe user32.lib ole32.lib oleaut32.lib shell32.lib advapi32.lib shlwapi.lib gdi32.lib
if errorlevel 1 exit /b 9

echo == built ==
dir GymFit.exe GymFit-Admin-Portable.exe GymFit-Setup.exe
