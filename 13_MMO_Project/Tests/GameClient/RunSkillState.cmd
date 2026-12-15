@echo off
setlocal
set "ROOT=%~dp0..\.."
set "OUT=%ROOT%\Build\Tests\SkillState"
if not exist "%OUT%" mkdir "%OUT%" || exit /b 1
pushd "%OUT%" || exit /b 1
cl /nologo /std:c++20 /DNDEBUG /EHsc /MD /utf-8 /W4 /WX /I"%ROOT%\Client\GameClientLib" /I"%ROOT%\Common\GameCoreLib" /I"%ROOT%\Common" /I"%ROOT%\GameData\Generated" "%~dp0SkillStateTests.cpp" "%ROOT%\Common\GameData\CGameDataReader.cpp" "%ROOT%\Client\GameClientLib\CSkillState.cpp" /Fe:SkillStateTests.exe || exit /b 1
SkillStateTests.exe "%ROOT%\GameData\Generated\Data\Client\Skill\Skill.cdat"
exit /b %errorlevel%
