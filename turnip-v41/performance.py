#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Check recorded Daedalus intervals locally. Never publish the input log."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parent


def fingerprint(root=ROOT):
    # Production inputs, including all pinned patches, with stable file order.
    digest = hashlib.sha256()
    for p in sorted(root.iterdir()):
        if p.suffix in ('.patch', '.h', '.py', '.sh', '.cc', '.cpp'):
            digest.update(p.name.encode() + b'\0' + hashlib.sha256(p.read_bytes()).digest())
    return digest.hexdigest()


def extract(log):
    # The submission summary precedes Frame stats, ordered-signal follows it.
    frames = list(re.finditer(r'^Frame stats: ([0-9.]+) FPS,.*?; (\d+) shader/pipeline compiles,.*?, (\d+) draws/frame', log, re.M))
    windows = []
    for i, frame in enumerate(frames):
        begin = frames[i-1].end() if i else 0
        end = frames[i+1].start() if i+1 < len(frames) else len(log)
        fps, compiles, draws = frame.groups()
        if int(draws) < 1800:
            continue
        before, after = log[begin:frame.start()], log[frame.end():end]
        segments = re.findall(r'^GPU load G-buffer: [0-9.]+ ms/sample, ([0-9.]+) segments/sample', after, re.M)
        if len(segments) == 1 and float(segments[0]) < 90:
            continue
        def one(pattern, text):
            found = re.findall(pattern, text, re.M)
            return float(found[0]) if len(found) == 1 else None
        windows.append(dict(
            draws=int(draws), fps=float(fps), compiles=int(compiles),
            gbuffer_segments=float(segments[0]) if len(segments)==1 else None,
            ordered_ms=one(r'^Elden completion ordered-signal: .*?, ([0-9.]+) elapsed-ms/frame', after),
            submit_us=one(r'^Submissions over [0-9.]+ s: [0-9.]+/s, vkQueueSubmit ([0-9.]+) us each', before),
            interval_ms=one(r'^GPU profile: ([0-9.]+) ms/sampled display interval', after),
            valid=one(r'^GPU profile quality: .*?valid (\d+), discarded 0, dropped marks 0', after),
        ))
    return windows


def passes(windows):
    if not isinstance(windows, list) or len(windows) < 3:
        return False
    for row in windows:
        if not isinstance(row, dict):
            return False
        for key in ('fps','compiles','draws','gbuffer_segments','ordered_ms','submit_us','interval_ms','valid'):
            value = row.get(key)
            if type(value) not in (int, float) or not math.isfinite(value) or value < 0:
                return False
        if not (row['draws'] >= 1800 and row['gbuffer_segments'] >= 90 and
                row['valid'] > 0 and row['compiles'] == 0 and row['fps'] >= 60 and
                0 < row['interval_ms'] <= 16.67 and row['ordered_ms'] < 0.3 and
                0 < row['submit_us'] < 90):
            return False
    return True


def accepted(record):
    return (isinstance(record, dict) and record.get('source') == fingerprint()
            and record.get('driver') == 'ER11' and passes(record.get('windows')))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('path', type=Path)
    parser.add_argument('--verify', action='store_true')
    parser.add_argument('--export', type=Path)
    args = parser.parse_args()
    raw = args.path.read_text(encoding='utf-8')
    if args.verify:
        return 0 if accepted(json.loads(raw)) else 1
    drivers = re.findall(r'^Vulkan: custom driver .*?/Turnip_V41_Elden_Ring_(ER\d+)/ loaded', raw, re.M)
    driver = drivers[0] if len(drivers) == 1 else None
    rows = extract(raw)
    print(driver, len(rows), 'high-draw windows, including missing profiles')
    for row in rows:
        print(row)
    if driver != 'ER11' or not re.search(r'^ER11 cmd set0=[1-9]', raw, re.M):
        print('Missing candidate driver or active command path')
        return 1
    if re.findall(r'^ER11 source=([a-f0-9]{64})$', raw, re.M).count(fingerprint()) == 0:
        print('No matching measured source fingerprint')
        return 1
    if not passes(rows):
        print('Insufficient evidence or missed target')
        return 1
    if args.export:
        # Export only after matching the measured driver to this checkout.
        with args.export.open('x', encoding='utf-8') as out:
            json.dump(dict(source=fingerprint(),driver=driver,windows=rows),out,indent=2)
    return 0


if __name__ == '__main__':
    sys.exit(main())
