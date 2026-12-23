@echo off
setlocal
set "ROOT=%~dp0..\.."
set "OUT=%ROOT%\Build\Tests\SelfMovement"
if not exist "%OUT%" mkdir "%OUT%" || exit /b 1
cl /nologo /std:c++20 /EHsc /MD /utf-8 /DUNICODE /D_UNICODE /I"%ROOT%\Client\GameClientLib" /I"%ROOT%\Common\GameCoreLib" /I"%ROOT%\Common\NetworkCommon" /I"%ROOT%\Client\ClientNetworkLib" /I"%ROOT%\Server\MHLib\includes" /I"%ROOT%\Common" /I"%ROOT%\GameData" /I"%ROOT%\GameData\Generated" /I"%ROOT%\GameData\Generated\Common" /I"%ROOT%\Common\Packet\Game\Generated\Common" /I"%ROOT%\Common\Packet\Game\Generated\Client" /Fo"%OUT%\SelfMovementTests.obj" /Fe"%OUT%\SelfMovementTests.exe" "%~dp0SelfMovementTests.cpp" "%ROOT%\Build\Unreal\NativeNetwork\14.50.35717\GameClientLib\GameClientLib.lib" "%ROOT%\Build\Unreal\NativeNetwork\14.50.35717\GameCoreLib\GameCoreLib.lib" "%ROOT%\Build\Unreal\NativeNetwork\14.50.35717\ClientNetworkLib\ClientNetworkLib.lib" "%ROOT%\Build\Unreal\NativeNetwork\14.50.35717\NetworkCommonLib\NetworkCommonLib.lib" || exit /b 1
call "%~dp0PrepareClientData.cmd" || exit /b 1
python -B "%~dp0SelfMovementWire.py"
exit /b %errorlevel%
