@echo off
setlocal
set "ROOT=%~dp0"
set "VCVARS=C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvarsall.bat"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VCVARS%" if exist "%VSWHERE%" for /f "delims=" %%I in ('"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath') do set "VCVARS=%%I\VC\Auxiliary\Build\vcvarsall.bat"
if not exist "%VCVARS%" (
    echo vcvarsall.bat not found - install Visual Studio with the C++ x86/x64 build tools
    exit /b 1
)
set "PATH=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer;%PATH%"
call "%VCVARS%" x86 >nul 2>&1 || exit /b 1

set "SRC=%ROOT%addon-src"
if not exist "%SRC%\plugin.cpp" if exist "%ROOT%src\plugin.cpp" set "SRC=%ROOT%src"
if defined HL2VRU_SRC set "SRC=%HL2VRU_SRC%"
set "SDK=%ROOT%..\sdk\sp\src"
if defined HL2VRU_SDK set "SDK=%HL2VRU_SDK%"
set "MH=%ROOT%..\minhook"
if defined HL2VRU_MINHOOK set "MH=%HL2VRU_MINHOOK%"
set "SDK_COMPAT="
if defined HL2VRU_SDK_LEGACY set "SDK_COMPAT=/DHL2VRU_LEGACY_SDK"
if not defined HL2VRU_SDK_LEGACY if exist "%SDK%\public\vgui_controls\PropertySheet.h" (
    findstr /C:"SetTabFont" "%SDK%\public\vgui_controls\PropertySheet.h" >nul
    if errorlevel 1 set "SDK_COMPAT=/DHL2VRU_LEGACY_SDK"
)

if not exist "%SRC%\plugin.cpp" (
    echo add-on sources not found in "%SRC%" - set HL2VRU_SRC
    exit /b 1
)
if not exist "%SDK%\public\tier1\convar.h" (
    echo Source SDK 2013 SP tree not found at "%SDK%" - set HL2VRU_SDK
    exit /b 1
)
for %%L in (tier0 tier1 vgui_controls vstdlib) do if not exist "%SDK%\lib\public\%%L.lib" (
    echo Source SDK library %%L.lib not found in "%SDK%\lib\public" - set HL2VRU_SDK to a complete SDK tree
    exit /b 1
)
if not exist "%MH%\include\MinHook.h" (
    echo MinHook headers not found at "%MH%" - set HL2VRU_MINHOOK
    exit /b 1
)
for %%F in (buffer.c hook.c trampoline.c hde\hde32.c) do if not exist "%MH%\src\%%F" (
    echo MinHook source "%MH%\src\%%F" not found - set HL2VRU_MINHOOK to a complete source tree
    exit /b 1
)

if not exist "%ROOT%obj" mkdir "%ROOT%obj"
set "OUT=%ROOT%out"
set "DIAGDEF="
set "ISDIAG="
if defined HL2VRU_DIAG (
    set "OUT=%ROOT%..\..\builds\diag"
    set "DIAGDEF=/DHL2VRU_DIAG"
    set "ISDIAG=1"
)
if not exist "%OUT%" mkdir "%OUT%"
del /q "%ROOT%obj\*.obj" "%ROOT%obj\vc.pdb" "%OUT%\hl2vru.pdb" "%OUT%\hl2vru.lib" "%OUT%\hl2vru.exp" >nul 2>&1
set INC=/I"%ROOT%include" /I"%SDK%\public" /I"%SDK%\public\tier0" /I"%SDK%\public\tier1" /I"%SDK%\common" /I"%MH%\include" /I"%SRC%"
set "DEFS=/DWIN32 /D_WIN32 /DNDEBUG /D_WINDOWS /D_USRDLL /DRAD_TELEMETRY_DISABLED /D_CRT_SECURE_NO_WARNINGS /D_CRT_NONSTDC_NO_DEPRECATE /D_ALLOW_RUNTIME_LIBRARY_MISMATCH /D_ALLOW_ITERATOR_DEBUG_LEVEL_MISMATCH /DVPROF_LEVEL=0 /DPLATFORM_WINDOWS_PC /DCOMPILER_MSVC /DCOMPILER_MSVC32 /DVGUI_USEKEYBINDINGMAPS"
rem Audit build: set HL2VRU_WARN=4 for a one-off /W4 warning audit (release default stays /W0).
set "WARN=/W0"
if defined HL2VRU_WARN set "WARN=/W%HL2VRU_WARN%"
rem menu.cpp needs native wchar_t (verified 2026-12-06: unified /Zc:wchar_t-
rem fails to link against vgui_controls.lib with 24 LNK2001s for wchar_t
rem overloads such as Label::SetText(unsigned short const *)); all other TUs
rem use /Zc:wchar_t- to match the SDK majority.
set "CFLAGS=/nologo /c /O2 /Oy- /MT /EHsc /GS- /Zi %WARN% /Zc:wchar_t- /Zc:forScope /std:c++17 /permissive /D_HAS_EXCEPTIONS=0 %SDK_COMPAT% %DEFS% %INC%"
for %%F in ("%SRC%\*.cpp") do (
    if /I "%%~nxF"=="menu.cpp" (
        cl %CFLAGS% %DIAGDEF% /Zc:wchar_t /Fo"%ROOT%obj\\" /Fd"%ROOT%obj\vc.pdb" "%%~F" || exit /b 1
    ) else (
        cl %CFLAGS% %DIAGDEF% /Fo"%ROOT%obj\\" /Fd"%ROOT%obj\vc.pdb" "%%~F" || exit /b 1
    )
)
cl %CFLAGS% %DIAGDEF% /Fo"%ROOT%obj\\" /Fd"%ROOT%obj\vc.pdb" "%SDK%\tier1\convar.cpp" "%SDK%\tier1\characterset.cpp" "%SDK%\tier1\utlbuffer.cpp" "%SDK%\tier1\utlstring.cpp" "%SDK%\tier1\interface.cpp" "%SDK%\public\filesystem_helpers.cpp" || exit /b 1
cl /nologo /c /O2 /MT /W0 %SDK_COMPAT% /I"%MH%\include" /Fo"%ROOT%obj\\" "%MH%\src\buffer.c" "%MH%\src\hook.c" "%MH%\src\trampoline.c" "%MH%\src\hde\hde32.c" || exit /b 1
link /nologo /DLL /DEBUG /OPT:REF /OPT:ICF /MACHINE:X86 /SAFESEH:NO /OUT:"%OUT%\hl2vru.dll" /PDB:"%OUT%\hl2vru.pdb" "%ROOT%obj\*.obj" "%SDK%\lib\public\tier0.lib" "%SDK%\lib\public\tier1.lib" "%SDK%\lib\public\vgui_controls.lib" "%SDK%\lib\public\vstdlib.lib" user32.lib kernel32.lib legacy_stdio_definitions.lib || exit /b 1
if not defined ISDIAG (
    copy /y "%OUT%\hl2vru.dll" "%ROOT%files\addons\hl2vru.dll" >nul || exit /b 1
    echo Updated release payload: files\addons\hl2vru.dll
)
echo BUILD OK
