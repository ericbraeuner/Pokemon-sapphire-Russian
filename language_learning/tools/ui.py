"""Compile bounded strings for C interfaces as well as script dialogue."""
import re
import build_demo as demo

def national_species_names(russian, latin, glyphs):
    root = demo.ROOT
    names_ru = demo.validate.load(root / 'language_learning/species_names_ru.json')
    source = (root / 'src/data/text/species_names_de.h').read_text(encoding='utf-8')
    names_de = dict(re.findall(r'\[SPECIES_(\w+)\]\s*=\s*_\("([^"]+)"\)', source))
    constants = (root / 'include/constants/species.h').read_text()
    count_header = (root / 'include/pokedex.h').read_text()
    count = int(re.search(r'^#define NATIONAL_DEX_COUNT (\d+)$', count_header, re.MULTILINE)[1])
    dex = {int(number): name for name, number in re.findall(
        r'^#define NATIONAL_DEX_(\w+) (\d+)$', constants, re.MULTILINE)
        if 1 <= int(number) <= count}
    if set(dex) != set(range(1, count + 1)) or not set(dex.values()) <= names_de.keys():
        raise ValueError('National Pokédex count and German species names disagree')
    if not names_ru.keys() <= set(dex.values()):
        raise ValueError('Unknown species in Russian National Pokédex names')

    parts = []
    pointers = ['\t.4byte 0, 0\n']
    for number in range(1, count + 1):
        name = dex[number]
        labels = []
        for tag, text, mapping, bitmap, font in (
            ('ru', names_ru.get(name), russian, glyphs, 0),
            ('de', names_de[name], latin, {}, 3),
        ):
            if text is None:
                labels.append('0')
                continue
            if len(demo.wrap(text, mapping, bitmap, 88)) != 1:
                raise ValueError(f'Species name too wide: {name}/{tag}')
            label = f'LearnerNationalName_{tag}_{number}'
            parts.append(demo.assembly_bytes(label, demo.message([text], mapping, bitmap, font, 88)))
            labels.append(label)
        pointers.append('\t.4byte ' + ', '.join(labels) + '\n')
    parts.append('\t.balign 4\ngLearnerNationalSpeciesNames::\n' + ''.join(pointers))
    return parts

def machine_items():
    constants = (demo.ROOT / 'include/constants/items.h').read_text()
    machines = re.findall(r'^#define (ITEM_(?:TM|HM)\d{2}_[A-Z0-9_]+) \d+$',
                          constants, re.MULTILINE)
    source = (demo.ROOT / 'src/party_menu.c').read_text(encoding='utf-8')
    move_table = source.split('const u16 TMHMMoves[] =', 1)[1].split('};', 1)[0]
    moves = re.findall(r'^\s*(MOVE_[A-Z0-9_]+),$', move_table, re.MULTILINE)
    if len(machines) != 58 or len(moves) != len(machines):
        raise ValueError('TM/HM item and move tables do not agree')
    names = demo.validate.load(demo.ROOT / 'language_learning/battle_names.json')
    result = {}
    for item, move in zip(machines, moves):
        if move not in names:
            raise ValueError(f'Missing bilingual TM/HM move: {move}')
        label = item.split('_', 2)[1]
        result[item] = {
            'ru': {'name': label, 'description': f'Учит: {names[move]["ru"]}.'},
            'de': {'name': label, 'description': f'Lehrt: {names[move]["de"]}.'},
        }
    return result

def generate(russian, latin, glyphs):
    entries = demo.validate.load(demo.ROOT / 'language_learning/ui.json')
    parts = national_species_names(russian, latin, glyphs)
    for name, languages in entries.items():
        if not re.fullmatch('[A-Za-z]+', name) or set(languages) != {'ru', 'de'}:
            raise ValueError('Invalid UI key or missing translation')
        for tag, mapping, font in [('ru', russian, 0), ('de', latin, 3)]:
            # The Pokédex PAGE panel is narrower than an ordinary message box.
            # Keep a safety margin so proportional Cyrillic glyphs do not clip.
            width = 104 if name.endswith(('Desc', 'Description')) else 152 if 'DexPage' in name else 184
            if width == 104 and len(demo.wrap(languages[tag], mapping, glyphs if tag == 'ru' else {}, width)) > 2:
                raise ValueError(f'Item description overflow: {name}/{tag}')
            parts.append(demo.assembly_bytes(f'LearnerUI_{tag}_{name}', demo.message(
                [languages[tag]], mapping, glyphs if tag == 'ru' else {}, font, max_width=width)))
    sources = demo.validate.load(demo.ROOT / 'language_learning/ui_sources.json')
    table = []
    for index, (symbol, entry) in enumerate(sources.items()):
        if not re.fullmatch('[A-Za-z_][A-Za-z0-9_]*', symbol):
            raise ValueError('Unsafe UI source symbol')
        labels = []
        for tag, mapping, font in [('ru', russian, 0), ('de', latin, 3)]:
            bitmap = glyphs if tag == 'ru' else {}
            if len(demo.wrap(entry[tag], mapping, bitmap, entry['width'])) > entry['lines']:
                raise ValueError(f'UI overflow: {symbol}/{tag}')
            label = f'LearnerFixed_{index}_{tag}'
            parts.append(demo.assembly_bytes(label, demo.message([entry[tag]], mapping, bitmap, font, entry['width'])))
            labels.append(label)
        table.append(f'\t.4byte {symbol}, ' + ', '.join(labels))
    import battle
    battle_parts, battle_table = battle.generate(russian, latin)
    parts.extend(battle_parts)
    table.extend(battle_table)
    import field_templates
    field_parts, field_table = field_templates.generate(russian, latin, glyphs)
    parts.extend(field_parts)
    table.extend(field_table)
    import trainer_eyes
    parts.extend(trainer_eyes.generate(russian, latin, glyphs))
    parts.append('\t.balign 4\ngLearnerUiTranslations::\n' + '\n'.join(table))
    parts.append(f'gLearnerUiTranslationCount::\n\t.2byte {len(table)}\n')
    items = demo.validate.load(demo.ROOT / 'language_learning/items.json')
    for item, translation in machine_items().items():
        items.setdefault(item, translation)
    item_constants = (demo.ROOT / 'include/constants/items.h').read_text()
    item_ids = {name: int(value) for name, value in re.findall(
        r'^#define (ITEM_[A-Z0-9_]+) (\d+)$', item_constants, re.MULTILINE)}
    if not set(items) <= set(item_ids):
        raise ValueError('Item catalogue contains an unknown item constant')
    item_table = []
    parts.append('#include "constants/items.h"\n')
    for index, (item, languages) in enumerate(sorted(items.items(), key=lambda entry: item_ids[entry[0]])):
        if not re.fullmatch(r'ITEM_[A-Z0-9_]+', item) or set(languages) != {'ru', 'de'}:
            raise ValueError(f'Invalid item catalogue entry: {item}')
        labels = {}
        for tag, mapping, font in [('ru', russian, 0), ('de', latin, 3)]:
            entry = languages[tag]
            if set(entry) != {'name', 'description'}:
                raise ValueError(f'Invalid item language entry: {item}/{tag}')
            bitmap = glyphs if tag == 'ru' else {}
            if len(demo.wrap(entry['name'], mapping, bitmap, 88)) != 1:
                raise ValueError(f'Item name overflow: {item}/{tag}')
            if len(demo.wrap(entry['description'], mapping, bitmap, 104)) > 2:
                raise ValueError(f'Item description overflow: {item}/{tag}')
            for kind in ('name', 'description'):
                label = f'LearnerItem_{index}_{tag}_{kind}'
                labels[tag, kind] = label
                parts.append(demo.assembly_bytes(label, demo.message(
                    [entry[kind]], mapping, bitmap, font,
                    max_width=88 if kind == 'name' else 104)))
        item_table.append(
            f'\t.2byte {item}, 0\n'
            f'\t.4byte {labels["ru", "name"]}, {labels["de", "name"]}\n'
            f'\t.4byte {labels["ru", "description"]}, {labels["de", "description"]}')
    parts.append('\t.balign 4\ngLearnerItemTranslations::\n' + '\n'.join(item_table))
    parts.append(f'gLearnerItemTranslationCount::\n\t.2byte {len(item_table)}\n')
    names = demo.validate.load(demo.ROOT / 'language_learning/map_names.json')
    constants = (demo.ROOT / 'include/constants/region_map_sections.h').read_text()
    ids = re.findall(r'^\s*(MAPSEC_[A-Z0-9_]+),', constants, re.M)
    ids = ids[:ids.index('MAPSEC_NONE')]
    if set(names) != set(ids):
        raise ValueError('Map labels must cover every named region section')
    table = []
    for index, section in enumerate(ids):
        labels = []
        for tag, mapping, font in [('ru', russian, 0), ('de', latin, 3)]:
            bitmap = glyphs if tag == 'ru' else {}
            if len(demo.wrap(names[section][tag], mapping, bitmap, 96)) != 1:
                raise ValueError(f'Map popup overflow: {section}/{tag}')
            label = f'LearnerMap_{index}_{tag}'
            parts.append(demo.assembly_bytes(label, demo.message([names[section][tag]], mapping, bitmap, font, 96)))
            labels.append(label)
        table.append('\t.4byte ' + ', '.join(labels))
    parts.append('\t.balign 4\ngLearnerMapNames::\n' + '\n'.join(table))
    parts.append(f'gLearnerMapNameCount::\n\t.2byte {len(table)}\n')
    return parts
