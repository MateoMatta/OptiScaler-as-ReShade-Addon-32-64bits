"""Picture album of harness-runs (user's request, 2026-12-25): one flat folder, harness-runs/_imagenes, with a hard link to
every picture saved in run-*/results. A hard link is the same file under a second name: no extra disk space, and Explorer
shows its thumbnail. Names: run-<date>-<time>-<what the picture shows>.png (Spanish, no accents).

  python -I -X utf8 link_images.py [--root harness-runs] [--runs run-A run-B]     only adds or renews links, never deletes a picture
  ... --check     changes nothing; exit 1 if a picture has no link or a link is not the same file

Side by side comparisons made for the user are linked too: every picture under --comparisons (default ..\\E1.14f-notes\\comparativas)
whose name already is run-<date>-<time>-comparacion-<what it compares>. A picture there with another name is reported.

Never edit a picture inside the album: it IS the evidence file. Removing a name from the album does not remove the evidence."""
import argparse
import os
import re
import sys

ALBUM = '_imagenes'
PICTURES = ('.png', '.jpg', '.jpeg', '.bmp')

CASES = {
    # Scene bench (E1.14f)
    'bench-unset': 'banco de escenas apagado',
    'bench-empty': 'banco de escenas vacio',
    'bench-beam-regular': 'columna movil regular',
    'bench-beam-random': 'columna movil aleatoria',
    'bench-hud-text': 'HUD fijo con texto',
    'bench-hud-moving': 'HUD en movimiento',
    'bench-particles': 'particulas',
    'bench-fire': 'fuego',
    'bench-fire-light': 'fuego con su luz',
    'bench-lamp': 'lampara',
    'bench-spot': 'foco',
    'bench-shadow-beam': 'sombra de la columna movil',
    'bench-shadow-light': 'sombra con luz movil',
    'bench-wall': 'pared lisa',
    'bench-cables': 'cables finos',
    'bench-glass': 'cristal',
    'bench-pan': 'paneo horizontal',
    'bench-turn': 'giro rapido horizontal',
    'bench-pan-v': 'paneo vertical',
    'bench-pan-d1': 'paneo diagonal derecha arriba',
    'bench-pan-d2': 'paneo diagonal derecha abajo',
    'bench-turn-v': 'giro rapido vertical',
    'bench-turn-d1': 'giro rapido diagonal derecha arriba',
    'bench-turn-d2': 'giro rapido diagonal derecha abajo',
    'bench-cut': 'corte de camara',
    'bench-all': 'escena con todo',
    'bench-all2': 'escena con todo, segunda corrida',
    'bench-move': 'objetos en movimiento',
    'bench-camera': 'camara en movimiento',
    'bench-light-fixed': 'luces fijas',
    'bench-light-dynamic': 'luces dinamicas',
    'bench-hud': 'HUD con camara en movimiento',
    'bench-taa': 'escena con todo, TAA',
    'bench-dlss': 'escena con todo, DLSS',
    'bench-dlss-pan': 'paneo diagonal con DLSS',
    'bench-shadow-off': 'control sin sombra de la columna',
    'bench-light-lamp': 'lampara dinamica sola',
    'bench-light-spot': 'foco dinamico solo',
    'bench-light-wall': 'luz dinamica de la pared sola',
    'bench-resize': 'cambio de tamano de ventana',
    'bench-bad-values': 'valores invalidos rechazados',
    # NativeSR (E1.14f1)
    'nsr-ref': 'referencia nativa 1920x1080', 'nsr-off': 'estirado de Windows con add-on en Off',
    'nsr-game': 'Upscaler Input en Game, sin NativeSR', 'nsr-easu': 'NativeSR EASU', 'nsr-bicubic': 'NativeSR bicubico',
    'nsr-bilinear': 'NativeSR bilineal', 'nsr-window': 'NativeSR en ventana', 'nsr-fill': 'NativeSR llenar la pantalla',
    'nsr-w3': 'NativeSR pantalla completa', 'nsr-w3-nomouse': 'control negativo, raton sin corregir',
    'nsr-w3-norestore': 'control negativo, ventana sin devolver', 'nsr-createfs43': 'NativeSR pantalla completa 4x3 con bandas',
    'nsr-lifecycle': 'NativeSR cambios de pantalla', 'nsr-black': 'control negativo, imagen negra provocada',
    'nsr-resizes': 'NativeSR tras 100 cambios de resolucion', 'nsr-inject': 'NativeSR con fallo provocado',
    'nsr-fg': 'NativeSR rechazado por frame generation', 'nsr-other': 'NativeSR con otra ventana',
    'nsr-blt': 'NativeSR swapchain blt', 'nsr-bgra': 'NativeSR formato BGRA', 'nsr-srgb': 'NativeSR formato sRGB',
    'nsr-aspect': 'NativeSR otra proporcion', 'nsr-modes': 'NativeSR cambio de modo',
    'nsr-release': 'NativeSR cierre desde otro hilo', 'nsr-releasing': 'NativeSR mensajes durante el cierre',
    'nsr-second': 'NativeSR segunda ventana', 'nsr-mt': 'NativeSR juego con dos hilos', 'nsr-poll': 'NativeSR raton leido por otro hilo',
    'nsr-alttab': 'NativeSR Alt+Tab', 'nsr-redevice': 'NativeSR segundo dispositivo', 'nsr-altenter': 'Alt+Enter',
    'nsr-dlss': 'NativeSR y DLSS del juego', 'nsr-moving': 'escena en movimiento', 'nsr-hud': 'escena con HUD',
    'nsr-wmsize': 'NativeSR cambio en WM_SIZE', 'nsr-moved': 'NativeSR ventana movida', 'nsr-noresize': 'NativeSR tamano rechazado',
    'nsr-otherchain': 'segunda swapchain en la ventana', 'nsr-minfull': 'NativeSR minimizado al pedir pantalla completa',
    'nsr-refused': 'NativeSR pantalla completa rechazada',
    # Original menu (E1.14e1b)
    'menu-never': 'menu, control sin abrir', 'menu-open': 'menu de OptiScaler', 'menu-lifecycle': 'menu tras cambios de pantalla',
    'menu-rgb10': 'menu en RGB10', 'menu-rgba16f': 'menu en RGBA16F', 'menu-bgra8': 'menu en BGRA8', 'menu-nodlss': 'menu sin DLSS',
    'menu-latedlss': 'menu con DLSS tardio', 'menu-save': 'menu Save Settings', 'menu-off': 'menu con add-on apagado',
    'menu-overlay': 'menu o panel de ReShade', 'menu-fsrfg': 'menu con FSR-FG', 'menu-xefg': 'menu con XeFG',
    'menu-ctrlkey': 'menu con tecla Ctrl', 'menu-reset': 'menu y panel tras cambio de tamano', 'menu-inputproc': 'menu con InputProcessing',
    'menu-mouse': 'menu con raton',
    # Frame generation, live multiplier (E1.14b2, E1.14e1b)
    'fg-live-dlssg': 'DLSS-G en caliente', 'fg-live-xefg': 'XeFG en caliente', 'fg-live-fsrfg': 'FSR-FG en caliente',
}
# Subfolders inside a case.
PARTS = {
    'ref': 'nativo 1920x1080', 'off': 'estirado de Windows', 'nsr': 'NativeSR', 'objects': 'nativo con la camara quieta',
    'assoc': 'NativeSR con Alt+Enter permitido', 'offassoc': 'add-on en Off con Alt+Enter permitido', 'full': 'pantalla completa',
    'fill': 'llenar la pantalla', 'move': 'movida por el juego', 'retarget': 'ResizeTarget', 'same': 'mismo tamano',
    'modeA': 'orden A', 'modeB': 'orden B', 'inject': 'fallo al primer cambio', 'later': 'fallo mas tarde', 'waitflag': 'swapchain con espera',
    'msaa4-nsr': 'MSAA con NativeSR', 'msaa4-off': 'MSAA sin NativeSR', 'overlap-nsr': 'solapada con NativeSR',
    'overlap-off': 'solapada sin NativeSR',
}
FILES = {
    'picture': '', 'left': 'al salir de pantalla completa', 'with': 'con DLSS activo', 'crop-ref': 'recorte nativo 1920x1080',
    'crop-off': 'recorte estirado de Windows', 'crop-nsr': 'recorte NativeSR', 'closed1': 'cerrado antes', 'closed2': 'cerrado despues',
    'open': 'abierto', 'menu': 'menu a la vista', 'reshade': 'panel de ReShade a la vista', 'after-resize': 'despues del cambio',
    'blocked': 'aviso de archivo bloqueado', 'later': 'mas tarde', 'other': 'la otra swapchain o ventana',
}
EVENTS = ('pantalla completa', 'en ventana', 'restaurado', 'swapchain recreada', 'tamano cambiado', 'tamano devuelto', 'otra ventana delante y detras')


def generators(folder, cache={}):
    """phase number -> multiplier, from fg-phases.txt beside the pictures."""
    if folder not in cache:
        try:
            with open(os.path.join(folder, 'fg-phases.txt'), encoding='utf-8', errors='replace') as f:
                cache[folder] = dict(re.findall(r'phase=(\d+) x=(\d+)', f.read()))
        except OSError:
            cache[folder] = {}
    return cache[folder]


def describe(folder, parts):
    """parts: path under results, split. Unknown names are kept as they are, so a new case still gets a usable name."""
    case, subs, stem = parts[0] if len(parts) > 1 else '', parts[1:-1], os.path.splitext(parts[-1])[0]
    words = [CASES.get(case, case)] + [PARTS.get(s, s) for s in subs]
    if case == 'nsr-altenter' and subs[:1] == ['off']:
        words[1] = 'add-on en Off'
    m = re.fullmatch(r'(phase|event|stop|frame|enter)(\d+)(?:-([ab]))?', stem)
    if m:
        kind, number, side = m.groups()
        if kind == 'phase':
            factor = generators(folder).get(number)
            words.append(f'fase {int(number):02d}' + (f' pedido x{factor}' if factor else ''))
        elif kind == 'event':
            words.append(f'paso {number}' + (f' {EVENTS[int(number)]}' if int(number) < len(EVENTS) else ''))
        else:
            words.append({'stop': 'fotograma', 'frame': 'captura', 'enter': 'pulsacion'}[kind] + f' {number}')
        if side:
            words.append({'a': 'captura 1', 'b': 'captura 2'}[side])
    else:
        words.append(FILES.get(stem, stem))
    text = '-'.join(w for w in words if w)
    return re.sub(r'[^A-Za-z0-9+.,_-]+', '_', text).strip('_-.')


def pictures(root, run):
    """(source, album name) of every picture of a run, always in the same order so a repeated name gets the same number."""
    base, used = os.path.join(root, run, 'results'), set()
    for folder, subs, files in os.walk(base):
        subs.sort()
        for f in sorted(files):
            if not f.lower().endswith(PICTURES):
                continue
            path = os.path.join(folder, f)
            text, ext = describe(folder, os.path.relpath(path, base).split(os.sep)), os.path.splitext(f)[1].lower()
            name, n = f'{run}-{text}{ext}', 1
            while name.lower() in used:
                n += 1
                name = f'{run}-{text}-{n}{ext}'
            used.add(name.lower())
            yield path, name


def comparisons(folder, runs):
    """(source, album name) of the comparison pictures; the name is None if it does not say its run."""
    for top, subs, files in os.walk(folder):
        subs.sort()
        for f in sorted(files):
            if f.lower().endswith(PICTURES):
                m = re.match(r'(run-\d{8}-\d{6})-comparacion-', f)
                if not m or runs is None or m.group(1) in runs:
                    yield os.path.join(top, f), f if m else None


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--root', default=os.path.normpath(os.path.join(here, '..', '..', '..', '..', 'harness-runs')))
    p.add_argument('--runs', nargs='*')
    p.add_argument('--comparisons', help='folder of the comparison pictures')
    p.add_argument('--check', action='store_true')
    a = p.parse_args()
    if not os.path.isdir(a.root):
        sys.exit(f'not found: {a.root}')
    runs = a.runs or sorted(n for n in os.listdir(a.root) if n.startswith('run-') and os.path.isdir(os.path.join(a.root, n)))
    album = os.path.join(a.root, ALBUM)
    new = renewed = same = bad = 0
    extra = a.comparisons or os.path.join(a.root, '..', '..', 'E1.14f-notes', 'comparativas')
    for sources in [pictures(a.root, run) for run in runs] + [comparisons(extra, set(a.runs) if a.runs else None)]:
        for source, name in sources:
            if name is None:
                bad += 1
                print(f'NAME_WITHOUT_RUN {source}')
                continue
            target = os.path.join(album, name)
            exists = os.path.exists(target)
            if exists and os.path.samefile(source, target):
                same += 1
                continue
            if a.check:
                bad += 1
                print(f'MISSING_OR_DIFFERENT {name}')
                continue
            os.makedirs(album, exist_ok=True)
            temporary = f'{target}.{os.getpid()}.tmp'
            try:
                os.link(source, temporary)
                os.replace(temporary, target)  # only the album's own name changes, never the evidence
            except OSError as e:
                bad += 1
                print(f'LINK_FAIL {name}: {e}')
                continue
            renewed += exists
            new += not exists
    print(f'IMAGES new={new} renewed={renewed} already={same} problems={bad} album={album}')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
