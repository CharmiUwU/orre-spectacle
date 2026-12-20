"""Build embedded, offline exhibition tables in the launcher's private game checkout."""
import json


def edits():
    # All replaced files are covered by the sealed port manifest. source.py normalizes
    # these exact insertions on rebuild and rejects any other source changes.
    main = 'int main(int argc, char** argv)\n{'
    host = "HOST_C = sorted(glob.glob(P + '/host/*.c'))"
    return {
        'host/main.c': [(main, '#include "orre11.inc"\n' + main +
                         '\n    if (!orre11_start()) return 1;\n    extern int orre11_menu(void);'
                         '\n    if (!orre11_menu()) return 0;')],
        'tools/link.py': [
            (host, host + " + [P + '/host/orre11_menu.m']"),
            ("    deps = HEADERS + INCLUDES.get(os.path.basename(src), [])",
             "    deps = HEADERS + INCLUDES.get(os.path.basename(src), [])\n"
             "    if src.endswith('/main.c'): deps += [P + '/host/orre11_paths.h']\n"
             "    if src.endswith('/xd/online.c'): deps += [P + '/host/xd/orre11_data.inc']"),
        ],
    }


def literal(value):
    return json.dumps(value, ensure_ascii=False)


def payload(value):
    return literal(json.dumps(value, separators=(',', ':'), ensure_ascii=False))


def render(deck, enabled):
    arena = [a for a in deck['arenas'] if a['id'] < 66 or 'stadiums' in enabled]
    shows = [s for s in deck['shows'] if s['pack'] in enabled]
    if not shows or not arena:
        raise ValueError('Missing base exhibition or arenas')
    out, entries = [], []
    for i, show in enumerate(shows):
        actions = show['actions']
        if not actions:
            raise ValueError('Empty exhibition')
        out.append('static const OrreAction orre11_moves_%d[] = {' % i)
        for side, slot, action in actions:
            out.append('    {%d,%d,%s},' % (side, slot, payload(action)))
        out.append('};')
        entries.append('    {%s,%s,orre11_moves_%d,%d},' %
                       (literal(show['title']), payload(show['start']), i, len(actions)))
    out.append('static const OrreBattle orre11_battles[] = {')
    out.extend(entries)
    out.append('};\nstatic const OrreArena orre11_arenas[] = {')
    for a in arena:
        out.append('    {%d,%s},' % (a['id'], literal(a['name'])))
    out.append('};\n')
    return '\n'.join(out)
