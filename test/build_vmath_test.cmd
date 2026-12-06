@echo off
setlocal
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul 2>&1 || exit /b 1
cd /d "%~dp0"
cl /nologo /O2 /EHsc /std:c++17 /I"..\..\HL2VRU-0.0.9\addon-src" vmath_test.cpp "..\..\HL2VRU-0.0.9\addon-src\vmath.cpp" /Fe:vmath_test.exe || exit /b 1
.\vmath_test.exe
exit /b %ERRORLEVEL%
