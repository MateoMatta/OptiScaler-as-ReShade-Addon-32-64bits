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
"""
import argparse, collections, concurrent.futures as cf, ctypes, hashlib, os, subprocess, sys, time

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


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('mode', choices=['inventory', 'link', 'compress', 'verify', 'finish'])
    ap.add_argument('--root', required=True)
    ap.add_argument('--runs', nargs='*')
    ap.add_argument('--inventory')
    ap.add_argument('--bin')
    ap.add_argument('--jobs', type=int, default=8)
    ap.add_argument('--compress-jobs', type=int, default=4)
    a = ap.parse_args()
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
