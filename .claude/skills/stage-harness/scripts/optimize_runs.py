"""Save disk space in harness-runs WITHOUT deleting any path: identical files become hard links, logs get LZX (WOF).

  python -I -X utf8 optimize_runs.py inventory --root <harness-runs> [--runs run-a run-b ...]
  python -I -X utf8 optimize_runs.py link      --root ... --inventory <tsv> --bin <demo bin folder>
  python -I -X utf8 optimize_runs.py compress  --root ... --inventory <tsv>
  python -I -X utf8 optimize_runs.py verify    --root ... --inventory <tsv>

inventory  writes <root>/_optimize/inventory-<time>.tsv: path, size, mtime_ns, sha256 of EVERY file (original dates live there).
link       same full sha256 + size, >= 64 KB. A temporary link is created next to the copy and swapped in atomically, so
           the path never disappears. A file whose size or date differs from the inventory is skipped and reported.
           Files that share an inode with the demo bin folder are never used as master (bin may be rewritten).
compress   compact /c /exe:lzx on *.log >= 64 KB; reads are transparent, contents do not change.
finish     the four steps for the given runs; unified-dx11-harness.ps1 calls it at the end of every run.
verify     re-hashes every inventoried path; exit 1 on any missing or different file.
Do not run while a harness is running. Editing a linked file edits all its copies.

NOTES MODE (several folders of work notes, not harness-runs): give --roots instead of --root.
  inventory|link|compress|verify|stats --roots A B --out <folder> [--inventory <tsv>] [--exclude PATTERN ...]
    [--link-ext .dll ...] [--compress-ext .raw ...] [--only <folder> ...] [--pause-file F ...] [--busy-file F]
    [--max-links N] [--budget SECONDS]
  Paths in the inventory are absolute. Junctions and symlinks are never followed. --exclude matches (fnmatch) the path
  relative to its root; "path" also excludes everything below it. A file with names outside the eligible set (another
  folder, a repository, an excluded folder) is neither linked, replaced nor compressed. Binaries in a build folder or
  next to sources are left alone (a linker may rewrite them in place). Exit 3: stopped by --budget or a pause file;
  run the same command again to continue.
"""
import argparse, collections, concurrent.futures as cf, ctypes, fnmatch, hashlib, os, subprocess, sys, time

MIN = 65536
MAX_LINKS = 1000   # NTFS allows 1024 names per file


def sha(path):
    h = hashlib.sha256()
    with open(path, 'rb', buffering=0) as f:
        while True:
            b = f.read(1 << 22)
            if not b:
                return h.hexdigest()
            h.update(b)


def on_disk(path):
    hi = ctypes.c_ulong(0)
    fn = ctypes.windll.kernel32.GetCompressedFileSizeW
    fn.argtypes = [ctypes.c_wchar_p, ctypes.POINTER(ctypes.c_ulong)]
    fn.restype = ctypes.c_ulong
    low = fn(path, ctypes.byref(hi))
    return (hi.value << 32) + low


def hash_paths(paths, jobs):
    """Hash each physical file once. Returns {path: (sha or None, stat or None)}."""
    st, first = {}, {}
    for p in paths:
        try:
            s = os.stat(p)
        except OSError:
            st[p] = None
            continue
        st[p] = s
        first.setdefault((s.st_dev, s.st_ino), p)

    def one(item):
        try:
            return item[0], sha(item[1])
        except OSError as e:
            print('READ_ERROR', item[1], e)
            return item[0], None
    with cf.ThreadPoolExecutor(jobs) as ex:
        digest = dict(ex.map(one, first.items()))
    return {p: (digest[(s.st_dev, s.st_ino)] if s else None, s) for p, s in st.items()}


def load(path):
    rows = []
    with open(path, encoding='utf-8') as f:
        for line in f:
            rel, size, mtime, digest = line.rstrip('\n').split('\t')
            rows.append((rel, int(size), int(mtime), digest))
    return rows


def physical(root, rows):
    seen, total = set(), 0
    for rel, *_ in rows:
        p = os.path.join(root, rel)
        s = os.stat(p)
        if (s.st_dev, s.st_ino) not in seen:
            seen.add((s.st_dev, s.st_ino))
            total += on_disk(p)
    return total


def inventory(a):
    names = a.runs or sorted(n for n in os.listdir(a.root) if n not in ('_optimize', '_imagenes'))
    paths = []
    for n in names:
        top = os.path.join(a.root, n)
        if not os.path.exists(top):
            sys.exit(f'not found: {top}')
        if os.path.isfile(top):
            paths.append(top)
        for d, _, fs in os.walk(top):
            paths += [os.path.join(d, f) for f in fs]
    res = hash_paths(paths, a.jobs)
    if any(h is None for h, _ in res.values()):
        sys.exit('INVENTORY_FAIL unreadable files, nothing written')
    out = os.path.join(a.root, '_optimize')
    os.makedirs(out, exist_ok=True)
    out = os.path.join(out, time.strftime(f'inventory-%Y%m%d-%H%M%S-{os.getpid()}.tsv'))
    with open(out, 'x', encoding='utf-8', newline='\n') as f:
        for p in paths:
            h, s = res[p]
            f.write(f'{os.path.relpath(p, a.root)}\t{s.st_size}\t{s.st_mtime_ns}\t{h}\n')
    print(f'INVENTORY files={len(paths)} path={out}')
    return out


def link(a, rows):
    protected = set()
    for d, _, fs in os.walk(a.bin):
        for f in fs:
            s = os.stat(os.path.join(d, f))
            protected.add((s.st_dev, s.st_ino))
    if not protected:
        sys.exit(f'bin folder is empty or missing: {a.bin}')
    groups = collections.defaultdict(list)
    for r in rows:
        if r[1] >= MIN:
            groups[(r[3], r[1])].append(r)
    linked = skipped = saved = 0
    for (_, size), members in groups.items():
        master = master_id = None
        count = 0
        for rel, _, mtime, _ in members:
            p = os.path.join(a.root, rel)
            s = os.stat(p)
            key = (s.st_dev, s.st_ino)
            if key in protected or key == master_id:
                continue        # already costs nothing extra
            # A linked file shows its master's date; only an untouched single file must match the inventory date.
            if s.st_size != size or (s.st_nlink == 1 and s.st_mtime_ns != mtime):
                print('SKIP_CHANGED', rel)
                skipped += 1
                continue
            if master is None or count >= MAX_LINKS:
                master, master_id, count = p, key, s.st_nlink
                continue
            tmp = p + '.lnk-tmp'
            try:
                os.link(master, tmp)
                try:
                    os.replace(tmp, p)
                except OSError:
                    os.unlink(tmp)      # our own temporary name
                    raise
            except OSError as e:
                print('SKIP_ERROR', rel, e)
                skipped += 1
                continue
            count += 1
            linked += 1
            if s.st_nlink == 1:
                saved += size
    print(f'LINK linked={linked} skipped={skipped} saved_gb={saved / 2**30:.2f}')
    return skipped == 0


def compress(a, rows):
    seen, todo = set(), []
    for rel, size, *_ in rows:
        p = os.path.join(a.root, rel)
        if size < MIN or not rel.lower().endswith('.log'):
            continue
        s = os.stat(p)
        if (s.st_dev, s.st_ino) not in seen:
            seen.add((s.st_dev, s.st_ino))
            if on_disk(p) >= size:
                todo.append(p)
    batches = [todo[i:i + 20] for i in range(0, len(todo), 20)]

    def one(b):
        r = subprocess.run(['compact.exe', '/c', '/i', '/q', '/exe:lzx', *b], stdin=subprocess.DEVNULL,
                           capture_output=True, timeout=1800)
        return r.returncode
    with cf.ThreadPoolExecutor(a.compress_jobs) as ex:
        bad = sum(1 for c in ex.map(one, batches) if c)
    print(f'COMPRESS files={len(todo)} failed_batches={bad}')
    return bad == 0


def verify(a, rows):
    res = hash_paths([os.path.join(a.root, r[0]) for r in rows], a.jobs)
    bad = 0
    for rel, size, _, digest in rows:
        h, s = res[os.path.join(a.root, rel)]
        if s is None or s.st_size != size or h != digest:
            print('MISMATCH', rel)
            bad += 1
    print(f'VERIFY files={len(rows)} mismatches={bad} status={"pass" if not bad else "FAIL"}')
    return bad == 0


BINARIES = ('.dll', '.exe', '.addon64')
DUMPS = ('.raw', '.vec', '.aux', '.flow', '.rgb', '.rgba', '.ref', '.ref1080', '.bin', '.dds', '.pfm', '.rdc',
         '.npy', '.ppm', '.bmp')
TMP = '.lnk-tmp'


def stop_reason(a):
    for f in a.pause_file or []:
        if os.path.exists(f):
            return 'PAUSE_FILE ' + f
    if a.budget and time.monotonic() - a.start > a.budget:
        return 'BUDGET'
    return None


def walk(top):
    """Every regular file below top. Reparse points (junctions, symlinks) are reported and never entered."""
    try:
        entries = sorted(os.scandir(top), key=lambda e: e.name)
    except NotADirectoryError:
        yield top
        return
    for e in entries:
        if e.stat(follow_symlinks=False).st_file_attributes & 0x400:
            print('SKIP_REPARSE', e.path)
        elif e.is_dir(follow_symlinks=False):
            yield from walk(e.path)
        else:
            yield e.path


def excluded(a, path):
    for root in a.roots:
        if path.lower().startswith(root.lower() + os.sep):
            rel = path[len(root) + 1:].replace('\\', '/').lower()
            for pat in a.exclude or []:
                pat = pat.replace('\\', '/').lower()
                if fnmatch.fnmatchcase(rel, pat) or fnmatch.fnmatchcase(rel, pat + '/*'):
                    return True
            return False
    return True


def listing(a):
    for top in a.only or a.roots:
        for p in walk(os.path.abspath(top)):
            if not excluded(a, p) and not p.endswith(TMP):
                yield p


def hash_cached(a, paths, cache):
    """{path: (sha, stat)}; each physical file is hashed once. Results are appended to cache, so a stop can resume."""
    done = {}
    if os.path.exists(cache):
        with open(cache, encoding='utf-8') as f:
            for line in f:
                part = line.rstrip('\n').split('\t')
                if len(part) == 4:
                    done[tuple(part[:3])] = part[3]
    st, todo = {}, {}
    for p in paths:
        try:
            s = os.stat(p)
        except OSError:
            st[p] = None
            continue
        st[p] = s
        key = (str(s.st_ino), str(s.st_size), str(s.st_mtime_ns))
        if key not in done:
            todo.setdefault(key, p)
    why = []

    def one(item):
        r = stop_reason(a)
        if r:
            why.append(r)
            return item[0], None
        try:
            return item[0], sha(item[1])
        except OSError as e:
            print('READ_ERROR', item[1], e)
            return item[0], None
    with cf.ThreadPoolExecutor(a.jobs) as ex, open(cache, 'a', encoding='utf-8', newline='\n') as f:
        for key, h in ex.map(one, todo.items()):
            if h:
                done[key] = h
                f.write('\t'.join(key) + '\t' + h + '\n')
                f.flush()
    if why:
        print(f'STOPPED {why[0]} hashed={len(done)}')
        sys.exit(3)
    return {p: (done.get((str(s.st_ino), str(s.st_size), str(s.st_mtime_ns))) if s else None, s) for p, s in st.items()}


def notes_inventory(a):
    paths = list(listing(a))
    cache = os.path.join(a.out, 'inventory-cache.tsv')
    res = hash_cached(a, paths, cache)
    bad = [p for p in paths if res[p][0] is None]
    for p in bad:
        print('UNREADABLE', p)
    out = os.path.join(a.out, time.strftime(f'inventory-%Y%m%d-%H%M%S-{os.getpid()}.tsv'))
    with open(out, 'x', encoding='utf-8', newline='\n') as f:
        for p in paths:
            h, s = res[p]
            if h:
                f.write(f'{p}\t{s.st_size}\t{s.st_mtime_ns}\t{h}\n')
    print(f'INVENTORY files={len(paths) - len(bad)} unreadable={len(bad)} path={out}')
    return not bad


def eligible(a, rows, exts):
    """Rows that may be linked or compressed, with their current stat. A file with a name outside this set is left out."""
    source_dirs = {}

    def build_output(p):
        d = os.path.dirname(p)
        if d not in source_dirs:
            source_dirs[d] = 'build' in d.lower().split(os.sep) or any(
                n.lower().endswith(('.cpp', '.obj')) for n in os.listdir(d))
        return source_dirs[d] and p.lower().endswith(BINARIES)
    keep, names = [], collections.Counter()
    for r in rows:
        p = r[0]
        if r[1] < MIN or not p.lower().endswith(exts) or excluded(a, p) or (a.only and not any(
                p.lower().startswith(os.path.abspath(o).lower() + os.sep) for o in a.only)):
            continue
        try:
            s = os.stat(p)
        except OSError:
            print('SKIP_MISSING', p)
            continue
        if build_output(p):
            continue
        keep.append((r, s))
    # names of each inode inside the eligible set, whatever --only selects
    for r in rows:
        p = r[0]
        if r[1] >= MIN and p.lower().endswith(tuple(a.link_ext) + tuple(a.compress_ext)) and not excluded(a, p):
            try:
                s = os.stat(p)
            except OSError:
                continue
            if not build_output(p):
                names[(s.st_dev, s.st_ino)] += 1
    out, shared = [], 0
    for r, s in keep:
        if s.st_nlink > names[(s.st_dev, s.st_ino)]:
            shared += 1
        else:
            out.append((r, s))
    if shared:
        print(f'LEFT_SHARED_OUTSIDE paths={shared}')
    return out


def notes_link(a, rows):
    groups = collections.defaultdict(list)
    for r, _ in eligible(a, rows, tuple(a.link_ext)):
        groups[(r[3], r[1])].append(r)
    linked = skipped = already = saved = 0
    stopped = None
    for (_, size), members in groups.items():
        stopped = stopped or stop_reason(a)
        if stopped:
            break
        dates = {m[2] for m in members}
        master = master_id = None
        count = 0
        for rel, _, mtime, _ in members:
            tmp = rel + TMP
            try:
                if os.path.lexists(tmp) and os.stat(tmp).st_nlink > 1:
                    os.unlink(tmp)          # our own temporary name, left by an interrupted run
                    print('REMOVED_OWN_TMP', tmp)
                s = os.stat(rel)
                key = (s.st_dev, s.st_ino)
                if key == master_id:
                    already += 1
                    continue
                # A file linked by an earlier run shows the date of another member of its group (it may be its only name
                # left), so a date other than its own is accepted only with the content hashed again.
                if s.st_size != size or (s.st_mtime_ns != mtime
                                         and (s.st_mtime_ns not in dates or sha(rel) != members[0][3])):
                    print('SKIP_CHANGED', rel)
                    skipped += 1
                    continue
                if master is None or count >= a.max_links:
                    master, master_id, count = rel, key, s.st_nlink
                    continue
                os.link(master, tmp)
                try:
                    os.replace(tmp, rel)
                except OSError:
                    os.unlink(tmp)          # our own temporary name
                    raise
            except OSError as e:
                print('SKIP_ERROR', rel, e)
                skipped += 1
                continue
            count += 1
            linked += 1
            if s.st_nlink == 1:
                saved += size
        if a.test_delay:
            time.sleep(a.test_delay)
    print(f'LINK groups={len(groups)} linked={linked} already={already} skipped={skipped} saved_gb={saved / 2**30:.2f}')
    if stopped:
        print('STOPPED', stopped)
        sys.exit(3)
    return skipped == 0


def notes_compress(a, rows):
    done_file = os.path.join(a.out, 'compress-done.tsv')
    done = set()
    if os.path.exists(done_file):
        with open(done_file, encoding='utf-8') as f:
            done = {line.rstrip('\n') for line in f}
    seen, todo = set(), []
    for r, s in eligible(a, rows, tuple(a.compress_ext)):
        key = f'{s.st_ino}\t{s.st_size}\t{s.st_mtime_ns}'
        if (s.st_dev, s.st_ino) in seen or key in done:
            continue
        seen.add((s.st_dev, s.st_ino))
        if on_disk(r[0]) < s.st_size:
            continue
        if s.st_size != r[1]:
            print('SKIP_CHANGED', r[0])
            continue
        todo.append((r[0], s.st_size, key))
    batches, size = [[]], 0
    for item in todo:
        if batches[-1] and (size >= 1 << 29 or len(batches[-1]) >= 20
                            or sum(len(x[0]) + 3 for x in batches[-1]) > 20000):
            batches.append([])
            size = 0
        batches[-1].append(item)
        size += item[1]
    why = []

    def one(b):
        r = stop_reason(a)
        if r or not b:
            why.extend([r] if r else [])
            return []
        p = subprocess.run(['compact.exe', '/c', '/i', '/q', '/exe:lzx', *[x[0] for x in b]], stdin=subprocess.DEVNULL,
                           capture_output=True, timeout=1800)
        if p.returncode:
            print('COMPACT_EXIT', p.returncode, 'first', b[0][0])
            return []       # nothing of this batch is recorded as done, so it is tried again
        return b
    count = left = 0
    with cf.ThreadPoolExecutor(a.compress_jobs) as ex, open(done_file, 'a', encoding='utf-8', newline='\n') as f:
        for b, ok in zip(batches, ex.map(one, batches)):
            for x in ok:
                f.write(x[2] + '\n')
            f.flush()
            count += len(ok)
            left += len(b) - len(ok)
    print(f'COMPRESS todo={len(todo)} done={count} left={left}')
    if why:
        print('STOPPED', why[0])
        sys.exit(3)
    return left == 0


def notes_verify(a, rows):
    cache = os.path.join(a.out, f'verify-cache-{a.tag}.tsv')
    if a.only:
        tops = tuple(os.path.abspath(o).lower() + os.sep for o in a.only)
        rows = [r for r in rows if r[0].lower().startswith(tops)]
    res = hash_cached(a, [r[0] for r in rows], cache)
    bad = 0
    for p, size, _, digest in rows:
        h, s = res[p]
        if s is None or s.st_size != size or h != digest:
            print('MISMATCH', p)
            bad += 1
    have = {r[0] for r in rows}
    new = [p for p in listing(a) if p not in have]
    for p in new[:20]:
        print('NEW_PATH', p)
    left = [p for t in a.only or a.roots for p in walk(os.path.abspath(t)) if p.endswith(TMP)]
    for p in left:
        print('LEFT_TMP', p)
    print(f'VERIFY files={len(rows)} mismatches={bad} new_paths={len(new)} left_tmp={len(left)} '
          f'status={"pass" if not bad and not left else "FAIL"}')
    return not bad and not left


def notes_stats(a, rows):
    seen, total, logical = set(), 0, 0
    for p, size, *_ in rows:
        s = os.stat(p)
        logical += size
        if (s.st_dev, s.st_ino) not in seen:
            seen.add((s.st_dev, s.st_ino))
            total += on_disk(p)
    print(f'STATS paths={len(rows)} files={len(seen)} logical_gb={logical / 2**30:.2f} on_disk_gb={total / 2**30:.2f}')
    return True


def notes_main(a):
    a.roots = [os.path.abspath(r) for r in a.roots]
    a.start = time.monotonic()
    if not a.out:
        sys.exit('--out is required with --roots')
    os.makedirs(a.out, exist_ok=True)
    reason = stop_reason(a)
    if reason:
        print('STOPPED', reason)
        sys.exit(3)
    if a.mode == 'inventory':
        sys.exit(0 if notes_inventory(a) else 1)
    if a.mode == 'finish' or not a.inventory:
        sys.exit('--inventory is required; finish is not available with --roots')
    rows = load(a.inventory)
    mine = False
    if a.busy_file and a.mode in ('link', 'compress') and not os.path.exists(a.busy_file):
        with open(a.busy_file, 'x') as f:
            f.write(f'optimize_runs.py {a.mode} pid {os.getpid()}\n')
        mine = True
    try:
        ok = {'link': notes_link, 'compress': notes_compress, 'verify': notes_verify, 'stats': notes_stats}[a.mode](a, rows)
    finally:
        if mine:
            os.remove(a.busy_file)          # the marker this process created
    sys.exit(0 if ok else 1)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('mode', choices=['inventory', 'link', 'compress', 'verify', 'finish', 'stats'])
    ap.add_argument('--root')
    ap.add_argument('--roots', nargs='+')
    ap.add_argument('--out')
    ap.add_argument('--exclude', nargs='*')
    ap.add_argument('--only', nargs='*')
    ap.add_argument('--link-ext', nargs='*', default=list(BINARIES + DUMPS + ('.gz',)))
    ap.add_argument('--compress-ext', nargs='*', default=list(DUMPS))
    ap.add_argument('--pause-file', nargs='*')
    ap.add_argument('--busy-file')
    ap.add_argument('--max-links', type=int, default=MAX_LINKS)
    ap.add_argument('--budget', type=float, default=0)
    ap.add_argument('--tag', default='final')
    ap.add_argument('--test-delay', type=float, default=0, help=argparse.SUPPRESS)
    ap.add_argument('--runs', nargs='*')
    ap.add_argument('--inventory')
    ap.add_argument('--bin')
    ap.add_argument('--jobs', type=int, default=8)
    ap.add_argument('--compress-jobs', type=int, default=4)
    a = ap.parse_args()
    if a.roots:
        notes_main(a)
    if not a.root or a.mode == 'stats':
        ap.error('--root is required (or --roots)')
    a.root = os.path.abspath(a.root)
    if a.mode == 'inventory':
        inventory(a)
        return
    if a.mode == 'finish':
        if not a.runs or not a.bin:
            ap.error('finish needs --runs and --bin')
        rows = load(inventory(a))
        sys.exit(0 if all([link(a, rows), compress(a, rows), verify(a, rows)]) else 1)
    if not a.inventory or (a.mode == 'link' and not a.bin):
        ap.error('--inventory is required (and --bin for link)')
    rows = load(a.inventory)
    if a.mode == 'verify':
        ok = verify(a, rows)
    else:
        before = physical(a.root, rows)
        ok = (link if a.mode == 'link' else compress)(a, rows)
        print(f'ON_DISK before_gb={before / 2**30:.2f} after_gb={physical(a.root, rows) / 2**30:.2f}')
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
