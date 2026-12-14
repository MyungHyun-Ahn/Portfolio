@echo off
setlocal
set "ROOT=%~dp0..\.."
set "OUT=%ROOT%\Build\Tests\Damage"
if not exist "%OUT%" mkdir "%OUT%" || exit /b 1
cl /nologo /std:c++20 /EHsc /MD /utf-8 /W4 /WX /I"%ROOT%\Common\GameCoreLib" /I"%ROOT%\GameData" /I"%ROOT%\GameData\Generated" /Fo"%OUT%\\" /Fe"%OUT%\DamageTests.exe" "%~dp0DamageTests.cpp" "%ROOT%\Common\GameCoreLib\Combat\Damage.cpp" || exit /b 1
"%OUT%\DamageTests.exe"
exit /b %errorlevel%
