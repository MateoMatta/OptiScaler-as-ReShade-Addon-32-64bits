#!/usr/bin/env python3
"""Compare the run tables of one map section with the run logs (read-only).

  python -I -X utf8 check_map_table.py --section "E1.14b1" --date 20261223 [--map FILE] [--runs DIR]

Table rows and bullets are read. For every backticked run time (`195746`) it checks that the run exists, that a PASS or
FAIL written right after it matches the harness, and that the logs closed cleanly. In table rows it also checks, against
all runs of the row: versions (a.b.c), DLL names, dlss_mad values and the last-frame ratio column.
Exit 0 = MAP_TABLE_OK, 2 = MAP_TABLE_ISSUES. It does not judge prose: what it cannot check is listed as NOT_CHECKED.
"""
import argparse
import glob
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', '..'))
CONTROLS = ('bilinear_dlss_mad', 'jitter_dlss_mad', 'antijitter_dlss_mad', 'nearest_dlss_mad')
RUN = re.compile(r'`(?:run-\d{8}-)?(\d{6})`')


def read(path):
    raw = open(path, 'rb').read()
    return raw.decode('utf-16' if raw[:2] in (b'\xff\xfe', b'\xfe\xff') else 'utf-8', 'replace')


def fields(line):
    return dict(re.findall(r'(\w+)=(\S+)', line))


def load(folder):
    """Facts of one run, from every line of its add-on logs and the harness output."""
    run = {'versions': set(), 'modules': set(), 'mads': {}, 'ratios': {}, 'dirty': [], 'closed': 0}
    out, err = (read(p) if os.path.exists(p) else '' for p in (folder + '/harness-stdout.log', folder + '/harness-stderr.log'))
    # A stopped run has no summary: its error output starts with '<case>: reason'. A run that was cut off has neither.
    stopped = any(err.lstrip().startswith(c + ': ') for c in os.listdir(folder + '/results')) if os.path.isdir(folder + '/results') else False
    summary = re.findall(r'HARNESS_SUMMARY passed=(\d+) failed=(\d+)', out)
    failed = stopped or 'HARNESS_FAILURE' in out + err or (summary and int(summary[-1][1]) > 0)
    run['verdict'] = 'FAIL' if failed else 'PASS' if summary and int(summary[-1][0]) > 0 else 'UNKNOWN'
    for path in glob.glob(folder + '/results/*/OptiScaler-ReShade_*.log'):
        controls = {}
        for line in read(path).splitlines():
            if 'event=addon_upscale_backend ' in line:
                f = fields(line)
                run['versions'].add(f.get('version', ''))
                run['modules'].update(m.lower() for m in f.get('module', '').split('+'))
            elif 'event=addon_upscale_trivial ' in line:
                f = fields(line)
                controls[f['frame']] = min(float(f[k]) for k in CONTROLS)
            elif 'event=addon_upscale result=' in line:
                f = fields(line)
                if 'dlss_mad' in f and 'frame' in f:
                    run['mads'][int(f['frame'])] = float(f['dlss_mad'])
            elif 'event=logger_shutdown' in line:
                run['closed'] += 1
                if re.search(r'\b(dropped|file_write_failed|truncated)=[1-9]', line):
                    run['dirty'].append(os.path.basename(path))
        for frame, best in controls.items():
            mad = run['mads'].get(int(frame), 0)
            if mad > 0:
                run['ratios'][int(frame)] = best / mad
    return run


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--section', required=True)
    ap.add_argument('--date', required=True)
    ap.add_argument('--map', default=os.path.join(ROOT, 'STAGE1_RESOURCE_MAP-NATIVE_ADD-ON_X64.md'))
    ap.add_argument('--runs', default=os.path.join(ROOT, 'harness-runs'))
    a = ap.parse_args()
    text = read(a.map).replace('\r\n', '\n')
    found = re.search(r'^## ' + re.escape(a.section) + r'\b.*?(?=^## |\Z)', text, re.M | re.S)
    if not found:
        sys.exit('section not found: ' + a.section)
    cache, issues, skipped, checks, header = {}, [], [], 0, []
    for line in found.group(0).split('\n'):
        row = line.startswith('|')
        cells = [c.strip() for c in line.strip('|').split('|')] if row else []
        if not row:
            header = []
        elif not header:
            header = cells
        runs = []
        for m in RUN.finditer(line):
            time = m.group(1)
            folder = os.path.join(a.runs, 'run-%s-%s' % (a.date, time))
            if not os.path.isdir(folder):
                issues.append('%s: run folder not found' % time)
                continue
            if time not in cache:
                cache[time] = load(folder)
            run = cache[time]
            runs.append(run)
            said = re.match(r'[\s*:,(]*(PASS|FAIL)\b', line[m.end():])
            if said:
                checks += 1
                if said.group(1) != run['verdict']:
                    issues.append('%s: map says %s, harness says %s' % (time, said.group(1), run['verdict']))
            else:
                skipped.append('%s: no PASS/FAIL right after it (harness: %s)' % (time, run['verdict']))
        evals = [r for r in runs if r['mads']]
        if not row or not evals:
            continue
        where = cells[0]
        versions = set().union(*(r['versions'] for r in evals))
        modules = set().union(*(r['modules'] for r in evals))
        for v in re.findall(r'(?<![\d.])\d+\.\d+\.\d+(?![\d.])', line):
            checks += 1
            if v not in versions:
                issues.append('%s: version %s, logs show %s' % (where, v, ','.join(sorted(versions))))
        for dll in re.findall(r'`([\w.]+\.dll)`', line):
            checks += 1
            if dll.lower() not in modules:
                issues.append('%s: module %s, logs show %s' % (where, dll, ','.join(sorted(modules))))
        mads = [x for r in evals for x in r['mads'].values()]
        ratios = [x for r in evals for x in r['ratios'].values()]
        for title, cell in zip(header, cells):
            for number in re.findall(r'(?<![\w.])(?:\d+\.\d+|\.\d+|0)(?![\w.]\d)', cell):
                value, digits = float(number), len(number.split('.')[1]) if '.' in number else 6
                pool = mads if 'dlss_mad' in title else ratios if title.lower().startswith('ratio') else None
                if pool is None:
                    continue
                checks += 1
                if not any(abs(value - x) <= 0.5 * 10 ** -digits + 1e-9 for x in pool):
                    issues.append('%s: %s = %s is in no log line of the row' % (where, title, number))
    for time, run in sorted(cache.items()):
        checks += 1
        if run['dirty'] or not run['closed']:
            issues.append('%s: log not closed cleanly (%s)' % (time, ','.join(run['dirty']) or 'no logger_shutdown'))
    for s in sorted(set(skipped)):
        print('NOT_CHECKED ' + s)
    for i in sorted(set(issues)):
        print('ISSUE ' + i)
    print('MAP_TABLE_%s section=%s runs=%d checks=%d issues=%d'
          % ('ISSUES' if issues else 'OK', a.section, len(cache), checks, len(set(issues))))
    return 2 if issues or not checks else 0


if __name__ == '__main__':
    sys.exit(main())
