"""Observe the running mesh, not intended movement or a product log marker."""
import re


def verify_pose(log, role, rest_positions):
    text = log.read_text(encoding='utf-8-sig', errors='replace')
    rows = re.findall(rf'event=pose role={role} id=(\d+) xy=([-.\d]+):([-.\d]+) asset=(\w+) speed=([-.\d]+) time=([-.\d]+) foot=([-.\d]+)', text)
    assert rows and len({row[0] for row in rows}) == 1, (role, 'missing or replaced actor')
    samples = [(float(x), float(y), float(v), float(clock), float(foot))
               for _, x, y, asset, v, clock, foot in rows if asset == 'BS_Idle_Walk_Run']
    travel = [p for p in samples if p[2] > 0]
    assert len(travel) > 1 and len({p[:2] for p in travel}) > 1, (role, 'no locomotion during travel', rows[:1])
    assert max(p[3] for p in travel) - min(p[3] for p in travel) > .03, (role, 'frozen playback')
    assert max(p[4] for p in travel) - min(p[4] for p in travel) > 1, (role, 'frozen component-space foot')
    for xy in rest_positions:
        idle = [p for p in samples if p[:2] == xy and p[2] == 0]
        assert len(idle) > 1 and max(p[3] for p in idle) - min(p[3] for p in idle) > .02, (role, 'no playing idle at', xy)
    print(f'{role}: travel samples={len(travel)}, foot range={min(p[4] for p in travel):.2f}..{max(p[4] for p in travel):.2f} cm; playing idle at {rest_positions}')
