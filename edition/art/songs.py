# -*- coding: utf-8 -*-
"""The songs of the music page: for music.py (the sound), dream_screen.py (the covers) and music_tab.h (the names).
What it is made of: patterns of names in the game; '+' before one: only the first time. Cover: level, x, y, side in its recording of 1280x720. Names: en fr de es it nl.
New songs at the end: the choice is saved by its number."""
def medley(*names): return [q for n in names for q in (n + r'_\d+_intro_\d+m', n + r'_\d+_\d+m', n + r'_\d+_outro_\d+m')]
SONGS = [
 ('jungle', [r'mus_jun_land_\d+_\d+m'], (0, 480, 110, 560), ('Jungle Stroll', 'Balade dans la jungle', 'Dschungelspaziergang', 'Paseo por la jungla', 'Passeggiata nella giungla', 'Junglewandeling')),
 ('forest', [r'mus_jun_foretsuspens_part_\d+_\d+m'], (9, 520, 120, 560), ('Deep in the Forest', 'Au fond de la forêt', 'Tief im Wald', 'En lo profundo del bosque', 'Nel cuore della foresta', 'Diep in het bos')),
 ('brawl', [r'mus_jun_joyeuxbaston_pizz_\d+_\d+m', r'mus_jun_joyeuxbaston_percus\d*_\d+_\d+m'], (1, 660, 100, 560), ('Merry Brawl', 'Joyeuse bagarre', 'Fröhliche Keilerei', 'Pelea alegre', 'Allegra rissa', 'Vrolijk knokken')),
 ('moskito', [r'+mus_jun_shooter_\d+_intro_\d+m', r'mus_jun_shooter_\d+_\d+m'], (6, 640, 80, 560), ('Moskito Ride', 'À dos de moskito', 'Moskito-Ritt', 'Vuelo en moskito', 'In volo sul moskito', 'Moskitovlucht')),
 ('desert', [r'mus_mus_desert_part_\d+_\d+m'], (16, 340, 110, 560), ('Desert Sands', 'Les sables du désert', 'Wüstensand', 'Arenas del desierto', 'Sabbie del deserto', 'Woestijnzand')),
 ('xylophone', [r'+mus_mus_classic_intro_\d+m', r'mus_mus_classic_xylo_\d+_\d+m'], (20, 640, 140, 560), ('Xylophone', 'Xylophone', 'Xylophon', 'Xilófono', 'Xilofono', 'Xylofoon')),
 ('funky', [r'rm_mus_suspensfunky_part\d+_\d+'], (25, 380, 140, 560), ('Funky',) * 6),
 ('wings', [r'+mus_mus_shooter_\d+_intro_\d+m', r'mus_mus_shooter_\d+_\d+m'], (24, 600, 100, 560), ('Desert Wings', 'Les ailes du désert', 'Wüstenflug', 'Alas del desierto', 'Ali del deserto', 'Woestijnvlucht')),
 ('fiesta', medley('mus_foo_paradise_suspens', 'mus_foo_paradise_fight', 'mus_foo_paradise_master'), (30, 660, 40, 560), ('Fiesta',) * 6),
 ('kitchen', medley('mus_foo_inferno_suspense', 'mus_foo_inferno_fight', 'mus_foo_inferno_masterdef'), (33, 640, 100, 560), ('Infernal Kitchen', 'Cuisine infernale', 'Höllenküche', 'Cocina infernal', 'Cucina infernale', 'Helse keuken')),
 ('lums', [r'+mus_glouglou_\d+_intro_\d+m', r'mus_glouglou_\d+_\d+m'], (42, 560, 150, 560), ('Singing Lums', 'Les Lums chanteurs', 'Singende Lums', 'Lums cantores', 'Lums canterini', 'Zingende Lums')),
 ('pirates', medley('mus_oce_suspense_beach', 'mus_oce_fight', 'mus_oce_poursuite'), (40, 640, 60, 560), ('Pirates!', 'Pirates !', 'Piraten!', '¡Piratas!', 'Pirati!', 'Piraten!')),
 ('abyss', [r'+mus_oce_abyss_suspens_\d+_intro_\d+m', r'mus_oce_abyss_suspens_\d+_\d+m'], (41, 300, 110, 560), ('The Abyss', 'Les abysses', 'Der Abgrund', 'El abismo', 'L\'abisso', 'De diepzee')),
 ('dream', [r'+mus_glouglou_dream_\d+_intro_\d+m', r'mus_glouglou_dream_\d+_\d+m'], (48, 60, 140, 560), ('Dream of the Sea', 'Rêve marin', 'Meerestraum', 'Sueño marino', 'Sogno marino', 'Zeedroom')),
 ('peaks', medley('mus_mou_suspens', 'mus_mountain_fight'), (52, 640, 80, 560), ('Mystic Peaks', 'Pics mystiques', 'Mystische Gipfel', 'Picos místicos', 'Vette mistiche', 'Mystieke toppen')),
 ('clockwork', medley('mus_mou_steampunk_suspens', 'mus_mou_steampunk_action', 'mus_mou_shtstpk'), (58, 640, 60, 560), ('Clockwork', 'Mécanique', 'Uhrwerk', 'Engranajes', 'Ingranaggi', 'Raderwerk')),
 ('chase', [r'mus_lod_poursuite_\d+_\d+m', r'mus_lod_poursuite_break_\d+_\d+m'], (63, 380, 60, 560), ('Chase!', 'Poursuite !', 'Verfolgungsjagd!', '¡Persecución!', 'Inseguimento!', 'Achtervolging!')),
 ('mama', [r'mus_lod_suspens\d*_\d+_\d+m', r'mus_lod_bigmama_\d+_\d+m'], (63, 700, 140, 560), ('Big Mama',) * 6),
 ('treasure', [r'+mus_coffre_\d+_intro_\d+m', r'mus_coffre_\d+_\d+m'], (34, 430, 110, 560), ('Runaway Treasure', 'Le trésor en fuite', 'Schatz auf der Flucht', 'El tesoro fugitivo', 'Il tesoro in fuga', 'Schat op de vlucht')),
 ('western', [r'dw_enniomorrico'], (22, 100, 130, 560), ('Western',) * 6),
 ('worldmap', [r'mus_menu_main_world', r'mus_menu_main', r'mus_menu_jungle', r'mus_menu_music', r'mus_menu_food', r'mus_menu_mountain'], (8, 640, 40, 560), ('World Map', 'Carte du monde', 'Weltkarte', 'Mapa del mundo', 'Mappa del mondo', 'Wereldkaart')),
 ('sail', [r'mus_menu_ocean'], (49, 640, 100, 560), ('Set Sail', 'Cap au large', 'Leinen los!', 'Rumbo al mar', 'Si salpa!', 'Het ruime sop')),
 ('boss', [r'mus_jun_bossplantarena_part\d+_\d+_\d+m'], (27, 390, 30, 560), ('Boss Battle', 'Combat de boss', 'Bosskampf', 'Batalla final', 'Scontro col boss', 'Baasgevecht')),
]
ONLINE = ('lums', 'jungle', 'sail', 'xylophone', 'fiesta', 'funky') # by turns in the online menu
def table():
    n = [s[0] for s in SONGS]; q = lambda t: 'u"%s"' % t.replace('"', '\\"')
    o = '// Made by edition/art/music.py out of songs.py.\nenum { TUNE_PODIUM, %s, TUNES }; // in music.pcm\n#define SONGS (TUNES - 1) // to choose from: 1 .. SONGS\n' % ', '.join('TUNE_' + k.upper() for k in n)
    o += '#define TUNES_ONLINE %s\n#ifdef SONG_NAMES\n' % ', '.join('TUNE_' + k.upper() for k in ONLINE)
    o += 'static const struct { uint8_t level; const uint16_t *name[LANGUAGES]; } kSongs[SONGS] = { // level: of its cover\n' + ''.join('   {%d, {%s}},\n' % (c[0], ', '.join(q(t) for t in t6)) for _, _, c, t6 in SONGS) + '};\n#endif\n'
    return o
