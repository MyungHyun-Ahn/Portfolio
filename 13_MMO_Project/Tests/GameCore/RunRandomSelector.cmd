@echo off
setlocal
set "ROOT=%~dp0..\.."
set "OUT=%ROOT%\Build\Tests\RandomSelector"
if not exist "%OUT%" mkdir "%OUT%" || exit /b 1
cl /nologo /std:c++20 /EHsc /MD /utf-8 /W4 /WX /I"%ROOT%\Common\GameCoreLib" /Fo"%OUT%\\" /Fe"%OUT%\RandomSelectorTests.exe" "%~dp0RandomSelectorTests.cpp" "%ROOT%\Common\GameCoreLib\Math\Random.cpp" || exit /b 1
"%OUT%\RandomSelectorTests.exe"
exit /b %errorlevel%
