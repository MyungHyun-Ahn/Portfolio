@echo off
rem Compiles the generated character record alone, then converts it to the packet type and compares the values.
setlocal
set "ROOT=%~dp0..\.."
set "OUT=%ROOT%\Build\Tests\CharacterProjection"
if not exist "%OUT%" mkdir "%OUT%" || exit /b 1
cl /nologo /std:c++20 /permissive- /W4 /WX /utf-8 /EHsc /Zs "%~dp0CompileDbCharacter.cpp" || exit /b 1
cl /nologo /std:c++20 /permissive- /W3 /WX /utf-8 /EHsc /MD /DNDEBUG /DUNICODE /D_UNICODE /I"%ROOT%\Common\NetworkCommon" /I"%ROOT%\Server\MHLib\includes" /Fo"%OUT%\\" /Fe"%OUT%\CharacterProjectionTests.exe" "%~dp0CharacterProjectionTests.cpp" "%ROOT%\Build\Common\Release\NetworkCommonLib\NetworkCommonLib.lib" || exit /b 1
"%OUT%\CharacterProjectionTests.exe"
exit /b %errorlevel%
