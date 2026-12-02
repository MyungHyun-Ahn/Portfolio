"""Exercise startup config validation without opening a listener."""
from pathlib import Path
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[2]


def check_world_config(executable):
    config = executable.with_name('Config.conf').read_text(encoding='utf-16')
    # A valid config must advance to the later endpoint check, not start networking.
    assert config.count('IP = 127.0.0.1;') == 1
    config = config.replace('IP = 127.0.0.1;', 'IP = 0.0.0.0;')
    setting = '- SECTOR_VIEW_RADIUS = 1;'
    assert config.count(setting) == 1
    with tempfile.TemporaryDirectory(prefix='game-world-config-') as temp:
        for radius in (None, '-1', '5', '1x', '9223372036854775808', '0', '1', '2', '3', '4'):
            valid = radius in ('0', '1', '2', '3', '4')
            replacement = '' if radius is None else f'- SECTOR_VIEW_RADIUS = {radius};'
            Path(temp, 'Config.conf').write_text(config.replace(setting, replacement), encoding='utf-16', newline='\r\n')
            result = subprocess.run([executable], cwd=temp, input=b'/exit\n', capture_output=True, timeout=10)
            expected = b'event=login_endpoint_rejected' if valid else b'event=config_invalid'
            assert result.returncode == 2 and expected in result.stdout, (radius, result)
            if not valid:
                assert b'World' in result.stdout and b'SECTOR_VIEW_RADIUS' in result.stdout, (radius, result)


if __name__ == '__main__':
    configuration = sys.argv[1]
    assert configuration in ('Debug', 'Release')
    check_world_config(ROOT / f'Build/Server/{configuration}/GameServer/GameServer.exe')
    print('PASS: required World sector view radius and inclusive range 0..4')
