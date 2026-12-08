@echo off
setlocal
set "ROOT=%~dp0..\.."
set "OUT=%ROOT%\Build\Tests\SkillRowRules"
if not exist "%OUT%" mkdir "%OUT%" || exit /b 1
cl /nologo /std:c++20 /EHsc /MD /utf-8 /W4 /WX /I"%ROOT%\GameData" /I"%ROOT%\GameData\Generated" /Fo"%OUT%\SkillRowRulesTests.obj" /Fe"%OUT%\SkillRowRulesTests.exe" "%~dp0SkillRowRulesTests.cpp" || exit /b 1
"%OUT%\SkillRowRulesTests.exe"
exit /b %errorlevel%
