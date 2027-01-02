@echo off
rem Compiles the buffer test with the generated chat packets and runs it. The test checks with assert, so NDEBUG stays undefined.
setlocal
set "ROOT=%~dp0..\.."
set "OUT=%ROOT%\Build\Tests\SerializableBuffer"
set "PACKET=%ROOT%\Common\Packet\Chatting\Generated"
if not exist "%OUT%" mkdir "%OUT%" || exit /b 1
rem The generated sources include the pch.h of the project that compiles them.
echo #pragma once>"%OUT%\pch.h"
cl /nologo /std:c++20 /permissive- /W3 /WX /utf-8 /EHsc /MD /DUNICODE /D_UNICODE /I"%OUT%" /I"%PACKET%\Common" /I"%ROOT%\Common\NetworkCommon" /I"%ROOT%\Server\MHLib\includes" /I"%ROOT%\Server\NetworkLib" /Fo"%OUT%\\" /Fe"%OUT%\SerializableBufferTests.exe" "%~dp0SerializableBufferTests.cpp" "%PACKET%\Client\ClientPacketDispatch.g.cpp" "%PACKET%\Server\ServerPacketSend.g.cpp" "%ROOT%\Build\Server\Release\ServerNetworkLib\ServerNetworkLib.lib" "%ROOT%\Build\Common\Release\NetworkCommonLib\NetworkCommonLib.lib" || exit /b 1
"%OUT%\SerializableBufferTests.exe"
exit /b %errorlevel%
