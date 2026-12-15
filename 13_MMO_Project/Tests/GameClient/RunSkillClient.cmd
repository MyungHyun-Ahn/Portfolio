@echo off
setlocal
set "ROOT=%~dp0..\.."
set "OUT=%ROOT%\Build\Tests\SkillClient"
if not exist "%OUT%" mkdir "%OUT%" || exit /b 1
cl /nologo /std:c++20 /DNDEBUG /EHsc /MD /utf-8 /DUNICODE /D_UNICODE /I"%ROOT%\Client\GameClientLib" /I"%ROOT%\Common" /I"%ROOT%\GameData" /I"%ROOT%\GameData\Generated" /I"%ROOT%\Common\GameCoreLib" /I"%ROOT%\Common\NetworkCommon" /I"%ROOT%\Client\ClientNetworkLib" /I"%ROOT%\Server\MHLib\includes" /I"%ROOT%\GameData\Generated\Common" /I"%ROOT%\Common\Packet\Game\Generated\Common" /I"%ROOT%\Common\Packet\Game\Generated\Client" /Fo"%OUT%\SkillClientTests.obj" /Fe"%OUT%\SkillClientTests.exe" "%~dp0SkillClientTests.cpp" "%ROOT%\Build\Unreal\NativeNetwork\14.50.35717\GameClientLib\GameClientLib.lib" "%ROOT%\Build\Unreal\NativeNetwork\14.50.35717\GameCoreLib\GameCoreLib.lib" "%ROOT%\Build\Unreal\NativeNetwork\14.50.35717\ClientNetworkLib\ClientNetworkLib.lib" "%ROOT%\Build\Unreal\NativeNetwork\14.50.35717\NetworkCommonLib\NetworkCommonLib.lib" || exit /b 1
set "TEST_CLIENT_DATA=%ROOT%\GameData\Generated\Data\Client"
python -B "%~dp0SkillClientWire.py" "%OUT%\SkillClientTests.exe"
exit /b %errorlevel%
