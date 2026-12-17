@echo off
setlocal
set "out=%~1"
set "webp=references\libwebp"
if not exist "%out%" mkdir "%out%" || exit /b 1
cl /nologo /c /TC /O2 /MT /MP /utf-8 /I%webp% /D_CRT_SECURE_NO_WARNINGS /Fo%out%\ %webp%\src\dec\*.c %webp%\src\demux\*.c %webp%\src\dsp\*.c %webp%\src\utils\*.c || exit /b 1
lib /nologo /out:"%out%\webp.lib" "%out%\*.obj"
exit /b %errorlevel%
