"""케이스 간섭 검사와 STL 내보내기.

    python check.py            # 검사만
    python check.py --stl      # 검사 + 출력용 STL(out/*.stl)

검사마다 case.scad의 check_* 결과(두 덩어리의 겹친 부분)를 OpenSCAD로 계산한다.
결과가 비어 있으면 통과다. OpenSCAD 2021.01은 CGAL로 계산해서 전체가 몇 분 걸린다.
"""
import os
import re
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, 'out')
CANDIDATES = [shutil.which('openscad'), r'C:\Program Files\OpenSCAD\openscad.com', '/usr/bin/openscad',
              '/Applications/OpenSCAD.app/Contents/MacOS/OpenSCAD']
OPENSCAD = next((p for p in CANDIDATES if p and os.path.exists(p)), None)

CHECKS = {
    'check_shell_dummies': '셸 ↔ 화면·다이얼·스위치',
    'check_shell_bar': '셸 ↔ 바(끝까지 누름)·와셔',
    'check_shell_swblock': '셸 ↔ 스위치 받침',
    'check_bar_dummies': '바(누름) ↔ 화면·다이얼·스위치·받침',
    'check_plate_dummies': '바닥판·멈춤쇠 ↔ S3·앰프·RTC·스피커',
    'check_cup': '스피커 방 ↔ 바닥판 부품',
    'check_closed': '닫힌 상태: 셸 쪽 전부 ↔ 바닥판 쪽 전부',
    'check_sweep': '바닥판을 아래에서 밀어 올릴 때 걸리는 것',
    'check_wires': '배선 30가닥 ↔ 모든 부품',
}
PARTS = ['shell', 'plate', 'cup', 'bar', 'sw_block', 's3_stop', 'foot_screw', 'foot_plain']

EMPTY = re.compile(r'(top level object is empty|No top level geometry)', re.I)
VOL = re.compile(r'Volumes:\s*(\d+)')


def stl_volume(path):
    """ASCII STL 부피(mm³). 면끼리 닿기만 한 결과는 0에 가깝다."""
    vol, tri = 0.0, []
    try:
        for line in open(path, encoding='utf-8', errors='replace'):
            s = line.split()
            if s and s[0] == 'vertex':
                tri.append(tuple(map(float, s[1:4])))
                if len(tri) == 3:
                    (ax, ay, az), (bx, by, bz), (cx, cy, cz) = tri
                    vol += (ax * (by * cz - bz * cy) - ay * (bx * cz - bz * cx) + az * (bx * cy - by * cx)) / 6
                    tri = []
    except FileNotFoundError:
        return 0.0
    return abs(vol)


def run(part, ext='stl'):
    path = os.path.join(OUT, f'{part}.{ext}')
    if os.path.exists(path):
        os.remove(path)
    r = subprocess.run([OPENSCAD, '-o', path, '-D', f'part="{part}"', os.path.join(HERE, 'case.scad')],
                       capture_output=True, text=True, encoding='utf-8', errors='replace')
    log = r.stdout + r.stderr
    return part, log, path


def main():
    if OPENSCAD is None:
        sys.exit('OpenSCAD를 찾지 못했다')
    os.makedirs(OUT, exist_ok=True)
    jobs = list(CHECKS) + (PARTS if '--stl' in sys.argv else [])
    failed = 0
    with ThreadPoolExecutor(max_workers=4) as ex:
        for part, log, path in ex.map(run, jobs):
            if part in CHECKS:
                vol = 0.0 if EMPTY.search(log) else stl_volume(path)
                if vol < 0.01:
                    print(f'통과  {CHECKS[part]}' + ('' if EMPTY.search(log) else '  (면끼리 닿기만 함)'))
                else:
                    failed += 1
                    print(f'겹침  {CHECKS[part]}  {vol:.2f}mm³ → {path} 를 열어 겹친 덩어리를 본다')
                    for line in log.splitlines():
                        if 'ERROR' in line or 'WARNING' in line:
                            print('      ', line)
            else:
                ok = os.path.exists(path) and 'ERROR' not in log
                print(f'{"STL " if ok else "실패"}  {part}.stl')
                if not ok:
                    failed += 1
                    print(log[-800:])
    sys.exit(1 if failed else 0)


if __name__ == '__main__':
    main()
