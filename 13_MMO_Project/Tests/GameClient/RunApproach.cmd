@echo off
setlocal
set "ROOT=%~dp0..\.."
set "OUT=%ROOT%\Build\Tests\Stage4"
set "LIBROOT=%ROOT%\Build\Unreal\NativeNetwork\14.50.35717"
if not exist "%OUT%" mkdir "%OUT%" || exit /b 1
cl /nologo /std:c++20 /EHsc /MD /utf-8 /I"%ROOT%\Client\GameClientLib" /I"%ROOT%\GameData\Generated\Common" /Fo"%OUT%\ApproachTests.obj" /Fe"%OUT%\ApproachTests.exe" "%~dp0ApproachTests.cpp" "%LIBROOT%\GameClientLib\GameClientLib.lib" "%LIBROOT%\GameCoreLib\GameCoreLib.lib" "%LIBROOT%\ClientNetworkLib\ClientNetworkLib.lib" "%LIBROOT%\NetworkCommonLib\NetworkCommonLib.lib" || exit /b 1
set "TEST_CLIENT_DATA=%ROOT%\GameData\Generated\Data\Client"
if not defined TEST_PYTHON set "TEST_PYTHON=python"
"%TEST_PYTHON%" -B "%~dp0ApproachWire.py" "%OUT%\ApproachTests.exe"
exit /b %errorlevel%
