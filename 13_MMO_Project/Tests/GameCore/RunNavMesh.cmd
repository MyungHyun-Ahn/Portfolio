@echo off
setlocal
set "ROOT=%~dp0..\.."
set "OUT=%ROOT%\Build\Tests\NavMesh"
if not exist "%OUT%" mkdir "%OUT%" || exit /b 1
cl /nologo /std:c++20 /EHsc /MD /O2 /utf-8 /W4 /WX /I"%ROOT%\Common\GameCoreLib" /Fo"%OUT%\\" /Fe"%OUT%\NavMeshTests.exe" "%~dp0NavMeshTests.cpp" "%ROOT%\Common\GameCoreLib\Navigation\CAStar.cpp" "%ROOT%\Common\GameCoreLib\Navigation\CNavMesh.cpp" "%ROOT%\Common\GameCoreLib\Movement\CMovementComponent.cpp" || exit /b 1
cd /d "%ROOT%"
"%OUT%\NavMeshTests.exe"
exit /b %errorlevel%
