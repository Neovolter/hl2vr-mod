@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul
set ROOT=%~dp0
set SRC=%ROOT%src
if defined HL2VRU_SRC set SRC=%HL2VRU_SRC%
set SDK=%ROOT%..\sdk\sp\src
set MH=%ROOT%..\minhook
if not exist "%ROOT%obj" mkdir "%ROOT%obj"
set OUT=%ROOT%out
set DIAGDEF=
if defined HL2VRU_DIAG (
    set OUT=%ROOT%..\..\builds\diag
    set DIAGDEF=/DHL2VRU_DIAG
)
if not exist "%OUT%" mkdir "%OUT%"
del /q "%ROOT%obj\*.obj" "%ROOT%obj\vc.pdb" "%OUT%\hl2vru.pdb" "%OUT%\hl2vru.lib" "%OUT%\hl2vru.exp" >nul 2>&1
set INC=/I"%ROOT%\include" /I"%SDK%\public" /I"%SDK%\public\tier0" /I"%SDK%\public\tier1" /I"%SDK%\common" /I"%MH%\include" /I"%SRC%"
set DEFS=/DWIN32 /D_WIN32 /DNDEBUG /D_WINDOWS /D_USRDLL /DRAD_TELEMETRY_DISABLED /D_CRT_SECURE_NO_WARNINGS /D_CRT_NONSTDC_NO_DEPRECATE /D_ALLOW_RUNTIME_LIBRARY_MISMATCH /D_ALLOW_ITERATOR_DEBUG_LEVEL_MISMATCH /DVPROF_LEVEL=0 /DPLATFORM_WINDOWS_PC /DCOMPILER_MSVC /DCOMPILER_MSVC32 /DVGUI_USEKEYBINDINGMAPS
set CFLAGS=/nologo /c /O2 /Oy- /MT /EHsc /GS- /Zi /W0 /Zc:wchar_t- /Zc:forScope /std:c++17 /permissive %DEFS% %INC%
for %%F in ("%SRC%\*.cpp") do (
    if /I "%%~nxF"=="menu.cpp" (
        cl %CFLAGS% %DIAGDEF% /Zc:wchar_t /Fo"%ROOT%obj\\" /Fd"%ROOT%obj\vc.pdb" "%%~F" || exit /b 1
    ) else (
        cl %CFLAGS% %DIAGDEF% /Fo"%ROOT%obj\\" /Fd"%ROOT%obj\vc.pdb" "%%~F" || exit /b 1
    )
)
cl %CFLAGS% %DIAGDEF% /Fo"%ROOT%obj\\" /Fd"%ROOT%obj\vc.pdb" "%SDK%\tier1\convar.cpp" "%SDK%\tier1\characterset.cpp" "%SDK%\tier1\utlbuffer.cpp" "%SDK%\tier1\utlstring.cpp" "%SDK%\tier1\interface.cpp" "%SDK%\public\filesystem_helpers.cpp" || exit /b 1
cl /nologo /c /O2 /MT /W0 /I"%MH%\include" /Fo"%ROOT%obj\\" "%MH%\src\buffer.c" "%MH%\src\hook.c" "%MH%\src\trampoline.c" "%MH%\src\hde\hde32.c" || exit /b 1
link /nologo /DLL /DEBUG /OPT:REF /OPT:ICF /MACHINE:X86 /SAFESEH:NO /OUT:"%OUT%\hl2vru.dll" /PDB:"%OUT%\hl2vru.pdb" "%ROOT%obj\*.obj" "%SDK%\lib\public\tier0.lib" "%SDK%\lib\public\tier1.lib" "%SDK%\lib\public\vgui_controls.lib" "%SDK%\lib\public\vstdlib.lib" user32.lib kernel32.lib legacy_stdio_definitions.lib || exit /b 1
echo BUILD OK
