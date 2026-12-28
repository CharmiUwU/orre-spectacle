"""The menu pictures drawn from the new models, and where each of them goes."""
import json
import struct

from tools.common import require

NOTHING = bytes(4)                      # stands for a menu picture that is missing


class Pictures:
    def __init__(self, folder, has_model):
        """has_model(row, form): is there a new model for this form?"""
        self.old, self.new = {}, {}
        alone = self._list(folder / 'more')                         # (only this picture is new, the others stay)
        kept = {(row['id'], row['form']) for row in alone}
        for row in self._list(folder):
            if row['tag'] == 'FORM' and not row['today']:
                self._add(row)
            else:
                self.old[self._key(row)] = row
        for row in self._list(folder / 'extra'):
            if row['tag'] == 'LOOK':
                if row['kind'] == 'face':
                    self._add(row)
            elif (row['id'], row['form']) in kept:
                continue
            elif not row['today'] and 'Mega' not in row['why']:
                self._add(row)
            elif has_model(row['id'], row['form']):
                self.old[self._key(row)] = row
        self.old.update((self._key(row), row) for row in alone)

    @staticmethod
    def _list(folder):
        rows = json.loads((folder / 'index.json').read_text(encoding='utf8'))
        for row in rows:
            row['path'] = folder / row['file']
        return rows

    @staticmethod
    def _key(row):
        return row['tag'], row['id'], row['form'], row['kind']

    def _add(self, row):
        self.new.setdefault((row['id'], row['form']), {})[row['kind']] = row

    def _read(self, row):
        data = row['path'].read_bytes()
        require(len(data) == row['bytes'], f'{row["file"]} has another size than its list says')
        return data

    def picture(self, tag, row, form, kind, old):
        """the new picture for one of the pack; the old one where there is none"""
        new = self.old.get((tag, row, form, kind))
        return self._read(new) if new and old else old

    def icons(self, tag, row, form, size, old):
        new = [self.old.get((tag, row, form, kind)) for kind in ('icon', 'icon-shiny')]
        if not new[0]:
            return size, old
        return (new[0]['w'], new[0]['h']), [self._read(x) if x else NOTHING for x in new]

    def write_faces(self, out, pack, known=None):
        """known: the forms that have a model. Without it only the rows of the pack are written"""
        have = set()
        with out.part('FFAC'):
            for row, form, head, face in pack.faces():
                out.row(head, [self.picture('FORM', row, form, 'face', face)])
                have.add((row, form))
            for (row, form), kinds in sorted(self.new.items()) if known is not None else ():
                if 'face' in kinds and (row, form) not in have and (not form or (row, form) in known):
                    out.row(struct.pack('>4H', row, form, 0, 0), [self._read(kinds['face'])])

    def write_boxes(self, out, pack, known):
        have = set()

        def write(row, form, bodies, size, icons):
            out.row(struct.pack('>2H', row, form), bodies)
            out.file.write(struct.pack('>2BH', *size, 0) + b''.join(icons))
        with out.part('FBOX'):
            for row, form, bodies, size, icons in pack.boxes():
                bodies = [self.picture('FORM', row, form, kind, old) for kind, old in zip(('body', 'body-shiny'), bodies)]
                write(row, form, bodies, *self.icons('FORM', row, form, size, icons))
                have.add((row, form))
            for (row, form), kinds in sorted(self.new.items()):
                if form and 'icon' in kinds and (row, form) not in have and (row, form) in known:
                    bodies, icons = ([self._read(kinds[k]) for k in (kind, kind + '-shiny')] for kind in ('body', 'icon'))
                    write(row, form, bodies, (kinds['icon']['w'], kinds['icon']['h']), icons)

    def write_icons(self, out, pack):
        with out.part('ICON'):
            for row, size, icons in pack.icons():
                size, icons = self.icons('SPEC', row, 0, size, icons)
                out.row(struct.pack('>H2B', row, *size) + b''.join(icons))
