def notifySlack(String status, String color) {
    slackSend channel: '#jenkins-build-alert', color: color, failOnError: false,
        message: "*${status}*\nJob: ${env.JOB_NAME}\nBuild: #${env.BUILD_NUMBER}\nURL: ${env.BUILD_URL}"
}

// build-server의 Release 더미를 두 더미 노드의 같은 경로(C:/MMO/GameDummy/<YYMMDD-HHMMSS>-GameDummy)로 복사한다.
// 노드마다 최신 5개만 남긴다. Run_GameDummy는 실행할 때 실행 폴더로 다시 복사하므로 여기 폴더는 실행 중에도 지울 수 있다.
def dummyNodes = ['windows-build-server-01', 'windows-dummy-server-01']
properties([disableConcurrentBuilds()])
try {
    timeout(time: 10, unit: 'MINUTES') {
        def release = ''
        node('windows-build-server-01') {
            stage('Pack Release DummyClient') {
                def packed = powershell(returnStdout: true, script: '''
$ErrorActionPreference = 'Stop'
$repo = 'C:/MyServer/Portfolio'
$source = 'C:/MyServer/Portfolio/13_MMO_Project/Build/Client/Release/DummyClient'
$package = Join-Path $env:WORKSPACE 'package'
foreach ($name in @('DummyClient.exe', 'DummyClient.pdb', 'DummyClientConfig.conf', 'Data')) {
    if (-not (Test-Path -LiteralPath (Join-Path $source $name))) { throw "$name is missing in $source. Run Build_GameServer_ALL first." }
}
if (Test-Path -LiteralPath $package) { Remove-Item -LiteralPath $package -Recurse -Force }
New-Item -Path $package -ItemType Directory | Out-Null
Copy-Item -LiteralPath (Join-Path $source 'DummyClient.exe'), (Join-Path $source 'DummyClient.pdb'), (Join-Path $source 'DummyClientConfig.conf') -Destination $package
Copy-Item -LiteralPath (Join-Path $source 'Data') -Destination $package -Recurse

$commit = (& git -C $repo rev-parse HEAD).Trim()
if ($LASTEXITCODE -ne 0) { throw 'git rev-parse failed.' }
$subject = (& git -C $repo log -1 --format=%s).Trim()
$branch = (& git -C $repo rev-parse --abbrev-ref HEAD).Trim()
$dirty = @(& git -C $repo status --porcelain).Count -ne 0
$built = (Get-Item -LiteralPath (Join-Path $source 'DummyClient.exe')).LastWriteTime.ToString('yyyy-MM-dd HH:mm:ss')
# 두 노드가 같은 폴더 이름을 쓰도록 이름은 여기서 한 번만 정한다.
$name = (Get-Date).ToString('yyMMdd-HHmmss') + '-GameDummy'
$lines = @(
    "commit=$commit",
    "subject=$subject",
    "branch=$branch",
    ('dirty=' + $dirty.ToString().ToLowerInvariant()),
    "built=$built",
    ('copy_build=' + $env:JOB_NAME + ' #' + $env:BUILD_NUMBER),
    "release=$name"
)
[IO.File]::WriteAllLines((Join-Path $package 'version.txt'), $lines, (New-Object Text.UTF8Encoding $false))
if ($dirty) { Write-Warning 'The build node working tree has uncommitted changes.' }
Write-Output $name
''').trim()
                // 폴더 이름은 출력의 마지막 줄이다.
                release = packed.substring(packed.lastIndexOf('\n') + 1).trim()
                echo "Release: ${release}"
                dir('package') {
                    stash name: 'gamedummy-release', includes: 'DummyClient.exe,DummyClient.pdb,DummyClientConfig.conf,Data/**,version.txt'
                }
            }
        }
        for (dummyNode in dummyNodes) {
            node(dummyNode) {
                stage("Copy to ${dummyNode}") {
                    dir("C:/MMO/GameDummy/${release}") {
                        unstash 'gamedummy-release'
                    }
                    powershell '''
$ErrorActionPreference = 'Stop'
$root = 'C:/MMO/GameDummy'
$keep = 5
$old = @(Get-ChildItem -LiteralPath $root -Directory | Where-Object { $PSItem.Name -match '^[0-9]{6}-[0-9]{6}-GameDummy$' } |
    Sort-Object Name -Descending | Select-Object -Skip $keep)
foreach ($folder in $old) {
    Remove-Item -LiteralPath $folder.FullName -Recurse -Force
    Write-Output ('Removed ' + $folder.Name)
}
Write-Output ($env:NODE_NAME + ': ' + ((Get-ChildItem -LiteralPath $root -Directory | Sort-Object Name -Descending | ForEach-Object { $PSItem.Name }) -join ', '))
'''
                }
            }
        }
    }
} catch (org.jenkinsci.plugins.workflow.steps.FlowInterruptedException interrupted) {
    throw interrupted
} catch (Exception failure) {
    notifySlack('DUMMY COPY FAILED', 'danger')
    throw failure
}
notifySlack('DUMMY COPY SUCCESS', 'good')
