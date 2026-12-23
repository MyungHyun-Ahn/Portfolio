@echo off
rem Builds the client data folder the tests read (tables + NavMesh) and points TEST_CLIENT_DATA at it.
set "TEST_CLIENT_DATA=%~dp0..\..\Build\Tests\ClientData"
robocopy "%~dp0..\..\GameData\Generated\Data\Client" "%TEST_CLIENT_DATA%" /E /NJH /NJS /NFL /NDL /NP >nul
if errorlevel 8 exit /b 1
robocopy "%~dp0..\..\GameData\NavMesh" "%TEST_CLIENT_DATA%\NavMesh" *.navmesh /NJH /NJS /NFL /NDL /NP >nul
if errorlevel 8 exit /b 1
exit /b 0
