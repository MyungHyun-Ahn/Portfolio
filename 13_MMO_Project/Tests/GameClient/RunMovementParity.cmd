@echo off
setlocal
set "ROOT=%~dp0..\.."
set "OUT=%ROOT%\Build\Tests\MovementParity"
set "LIBROOT=%ROOT%\Build\Unreal\NativeNetwork\14.50.35717"
if not exist "%OUT%" mkdir "%OUT%" || exit /b 1
cl /nologo /std:c++20 /EHsc /MD /utf-8 /I"%ROOT%\Common\GameCoreLib" /I"%ROOT%\Client\GameClientLib" /Fo"%OUT%\MovementParityTests.obj" /Fe"%OUT%\MovementParityTests.exe" "%~dp0MovementParityTests.cpp" "%LIBROOT%\GameClientLib\GameClientLib.lib" "%LIBROOT%\GameCoreLib\GameCoreLib.lib" || exit /b 1
"%OUT%\MovementParityTests.exe"
exit /b %errorlevel%
