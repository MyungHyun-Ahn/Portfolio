@echo off
setlocal
set "ROOT=%~dp0..\.."
set "OUT=%ROOT%\Build\Tests\Shape"
if not exist "%OUT%" mkdir "%OUT%" || exit /b 1
cl /nologo /std:c++20 /EHsc /MD /utf-8 /W4 /WX /I"%ROOT%\Common\GameCoreLib" /I"%ROOT%\GameData" /I"%ROOT%\GameData\Generated" /Fo"%OUT%\\" /Fe"%OUT%\ShapeTests.exe" "%~dp0ShapeTests.cpp" "%ROOT%\Common\GameCoreLib\Geometry\Shape.cpp" || exit /b 1
"%OUT%\ShapeTests.exe"
exit /b %errorlevel%
