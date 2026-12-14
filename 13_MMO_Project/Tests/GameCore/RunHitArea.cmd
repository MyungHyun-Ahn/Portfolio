@echo off
setlocal
set "ROOT=%~dp0..\.."
set "OUT=%ROOT%\Build\Tests\HitArea"
if not exist "%OUT%" mkdir "%OUT%" || exit /b 1
cl /nologo /std:c++20 /EHsc /MD /utf-8 /W4 /WX /I"%ROOT%\Common\GameCoreLib" /I"%ROOT%\GameData" /I"%ROOT%\GameData\Generated" /Fo"%OUT%\\" /Fe"%OUT%\HitAreaTests.exe" "%~dp0HitAreaTests.cpp" "%ROOT%\Common\GameCoreLib\Combat\HitArea.cpp" || exit /b 1
"%OUT%\HitAreaTests.exe"
exit /b %errorlevel%
