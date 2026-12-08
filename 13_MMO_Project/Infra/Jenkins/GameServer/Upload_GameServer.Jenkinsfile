def notifySlack(String status, String color) {
    slackSend channel: '#jenkins-build-alert', color: color, failOnError: false,
        message: "*${status}*\nJob: ${env.JOB_NAME}\nBuild: #${env.BUILD_NUMBER}\nURL: ${env.BUILD_URL}"
}

// build-server의 Release 결과물을 game-server의 배포 폴더(C:/MMO/GameServer/<YYMMDD-HHMMSS>-GameServer)로 보낸다.
// 배포 폴더는 지우지 않고 쌓는다. 정리는 사람이 한다.
properties([disableConcurrentBuilds()])
try {
    timeout(time: 10, unit: 'MINUTES') {
        node('windows-build-server-01') {
            stage('Pack Release GameServer') {
                powershell '''
$ErrorActionPreference = 'Stop'
$repo = 'C:/MyServer/Portfolio'
$source = 'C:/MyServer/Portfolio/13_MMO_Project/Build/Server/Release/GameServer'
$package = Join-Path $env:WORKSPACE 'package'
foreach ($name in @('GameServer.exe', 'GameServer.pdb', 'Config.conf', 'Data')) {
    if (-not (Test-Path -LiteralPath (Join-Path $source $name))) { throw "$name is missing in $source. Run Build_GameServer_ALL first." }
}
if (Test-Path -LiteralPath $package) { Remove-Item -LiteralPath $package -Recurse -Force }
New-Item -Path $package -ItemType Directory | Out-Null
Copy-Item -LiteralPath (Join-Path $source 'GameServer.exe'), (Join-Path $source 'GameServer.pdb'), (Join-Path $source 'Config.conf') -Destination $package
Copy-Item -LiteralPath (Join-Path $source 'Data') -Destination $package -Recurse

$commit = (& git -C $repo rev-parse HEAD).Trim()
if ($LASTEXITCODE -ne 0) { throw 'git rev-parse failed.' }
$subject = (& git -C $repo log -1 --format=%s).Trim()
$branch = (& git -C $repo rev-parse --abbrev-ref HEAD).Trim()
$dirty = @(& git -C $repo status --porcelain).Count -ne 0
$built = (Get-Item -LiteralPath (Join-Path $source 'GameServer.exe')).LastWriteTime.ToString('yyyy-MM-dd HH:mm:ss')
$lines = @(
    "commit=$commit",
    "subject=$subject",
    "branch=$branch",
    ('dirty=' + $dirty.ToString().ToLowerInvariant()),
    "built=$built",
    ('upload_build=' + $env:JOB_NAME + ' #' + $env:BUILD_NUMBER)
)
[IO.File]::WriteAllLines((Join-Path $package 'version.txt'), $lines, (New-Object Text.UTF8Encoding $false))
Write-Output ('Packed ' + $commit + ' (' + $subject + ')')
if ($dirty) { Write-Warning 'The build node working tree has uncommitted changes.' }
'''
                dir('package') {
                    stash name: 'gameserver-release', includes: 'GameServer.exe,GameServer.pdb,Config.conf,Data/**,version.txt'
                }
            }
        }
        node('windows-game-server-01') {
            stage('Upload to game-server') {
                def release = powershell(returnStdout: true, script: '''
$ErrorActionPreference = 'Stop'
$root = 'C:/MMO/GameServer'
$name = (Get-Date).ToString('yyMMdd-HHmmss') + '-GameServer'
$target = Join-Path $root $name
if (Test-Path -LiteralPath $target) { throw "$target already exists." }
New-Item -Path $target -ItemType Directory -Force | Out-Null
Write-Output $name
''').trim()
                dir("C:/MMO/GameServer/${release}") {
                    unstash 'gameserver-release'
                    powershell '''
$ErrorActionPreference = 'Stop'
$version = Join-Path (Get-Location) 'version.txt'
[IO.File]::AppendAllLines($version, [string[]]@(('release=' + (Split-Path -Leaf (Get-Location))), ('uploaded=' + (Get-Date).ToString('yyyy-MM-dd HH:mm:ss'))), (New-Object Text.UTF8Encoding $false))
Write-Output ('Uploaded to ' + (Get-Location))
Get-Content -LiteralPath $version -Encoding UTF8 | Write-Output
'''
                }
            }
        }
    }
} catch (org.jenkinsci.plugins.workflow.steps.FlowInterruptedException interrupted) {
    throw interrupted
} catch (Exception failure) {
    notifySlack('UPLOAD FAILED', 'danger')
    throw failure
}
notifySlack('UPLOAD SUCCESS', 'good')
