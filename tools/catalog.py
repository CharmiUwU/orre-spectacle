"""Write a local, self-contained searchable index of the generated picker."""
from html import escape
import json
from pathlib import Path
from tools.common import ROOT,write_json


def create(out,enabled):
    deck=json.loads((ROOT/'engine/exhibitions.json').read_text())
    shows=[s for s in deck['shows'] if s['pack'] in enabled]
    venues=[v for v in deck['arenas'] if v['id']<66 or 'stadiums' in enabled]
    write_json(out/'Exhibitions.json',dict(arenas=venues,shows=shows))
    rows=[]
    for i,s in enumerate(shows,1):
        teams=[' + '.join(p['species'] for p in t) for t in s['start']['teams']]
        rows.append(f'<li data-tab="shows"><small>Exhibition {i:02} · {escape(s["start"]["format"])}</small>'
                    f'<strong>{escape(s["title"])}</strong><span>{escape(" vs ".join(teams))}</span></li>')
    for v in venues:
        key=f'{v["id"]:02d}'
        preview=out/'Previews'/(key+'.jpg')
        image=(f'<img loading="lazy" src="../Previews/{key}.jpg" alt="">' if preview.is_file() else '')
        rows.append(f'<li data-tab="venues">{image}<small>Venue {key}</small>'
                    f'<strong>{escape(v["name"])}</strong><span>{escape(v["place"])}</span></li>')
    target=out/'Catalog'
    target.mkdir()
    template=(ROOT/'tools/catalog.html').read_text()
    (target/'index.html').write_text(template.replace('%%SHOWS%%',str(len(shows))).replace(
        '%%VENUES%%',str(len(venues))).replace('%%ROWS%%','\n'.join(rows)))
