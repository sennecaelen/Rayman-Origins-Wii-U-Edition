"""Rewrite controller texts in Rayman Origins' localisation.loc for the Wii U port.

The port presents the Wii U GamePad and Pro Controller to the game as Classic Controllers
(same buttons in the same places). This adds texts 9049 (GamePad) and 9050 (Pro Controller)
next to text 4049 ("The controls are in Classic style."), which the port shows instead of
4049 for those controllers (src/loc_hook.c), makes the Wii Remote disconnect message
controller-neutral, for all six languages, and writes a new file for
sd:/rayman/mods/localisation/localisation.loc (the port reads files in sd:/rayman/mods/
instead of the disc files; the original stays).

File layout: u32 language count; per language: u32 language id, u32 string count, then per
string: u32 string id, u32 length (UTF-16 units), UTF-16BE text. Then a voice table, kept.

usage: loc_patch.py <original localisation.loc> <output localisation.loc>
"""
import struct
import sys

EN, FR, DE, ES, IT, NL = 0, 1, 3, 4, 5, 12
ADD = {
    9049: {  # Wii U GamePad (shown instead of 4049)
        EN: 'The controls are in Wii U GamePad style.',
        FR: 'Les commandes sont en mode Wii U GamePad.',
        DE: 'Steuerung im Wii U GamePad-Modus',
        ES: 'Los controles están en modo Wii U GamePad.',
        IT: 'I comandi sono in configurazione Wii U GamePad.',
        NL: 'Je gebruikt nu de Wii U GamePad-combinatie.',
    },
    9050: {  # Wii U Pro Controller (shown instead of 4049)
        EN: 'The controls are in Wii U Pro Controller style.',
        FR: 'Les commandes sont en mode manette Wii U Pro.',
        DE: 'Steuerung im Wii U Pro Controller-Modus',
        ES: 'Los controles están en modo Mando Pro de Wii U.',
        IT: 'I comandi sono in configurazione Wii U Pro Controller.',
        NL: 'Je gebruikt nu de Wii U Pro Controller-combinatie.',
    },
    # The Controls page of the pause menus (menu_patch.py, src/controls.c)
    9100: {EN: 'Controls', FR: 'Commandes', DE: 'Steuerung', ES: 'Controles', IT: 'Comandi', NL: 'Besturing'},
    9101: {EN: 'Back', FR: 'Retour', DE: 'Zurück', ES: 'Atrás', IT: 'Indietro', NL: 'Terug'},
    9102: {EN: 'Players', FR: 'Joueurs', DE: 'Spieler', ES: 'Jugadores', IT: 'Giocatori', NL: 'Spelers'},
    9103: {EN: 'Turn on or off', FR: 'Activer/désactiver', DE: 'An- oder ausschalten', ES: 'Activar o desactivar', IT: 'Attiva o disattiva', NL: 'Aan- of uitzetten'},
    9104: {EN: 'Language', FR: 'Langue', DE: 'Sprache', ES: 'Idioma', IT: 'Lingua', NL: 'Taal'},
    # jump: 0 A and B, 1 A, 2 B
    9110: {EN: 'Jump: A and B', FR: 'Saut\xa0: A et B', DE: 'Springen: A und B', ES: 'Saltar: A y B', IT: 'Salto: A e B', NL: 'Springen: A en B'},
    9111: {EN: 'Jump: A', FR: 'Saut\xa0: A', DE: 'Springen: A', ES: 'Saltar: A', IT: 'Salto: A', NL: 'Springen: A'},
    9112: {EN: 'Jump: B', FR: 'Saut\xa0: B', DE: 'Springen: B', ES: 'Saltar: B', IT: 'Salto: B', NL: 'Springen: B'},
    # buttons: 0 Nintendo, 1 Xbox
    9120: {EN: 'Buttons: Nintendo', FR: 'Boutons\xa0: Nintendo', DE: 'Tasten: Nintendo', ES: 'Botones: Nintendo', IT: 'Pulsanti: Nintendo', NL: 'Knoppen: Nintendo'},
    9121: {EN: 'Buttons: Xbox', FR: 'Boutons\xa0: Xbox', DE: 'Tasten: Xbox', ES: 'Botones: Xbox', IT: 'Pulsanti: Xbox', NL: 'Knoppen: Xbox'},
    # vibration: 0 on, 1 off
    9130: {EN: 'Vibration: On', FR: 'Vibrations\xa0: oui', DE: 'Vibration: An', ES: 'Vibración: Sí', IT: 'Vibrazione: Sì', NL: 'Trillen: Aan'},
    9131: {EN: 'Vibration: Off', FR: 'Vibrations\xa0: non', DE: 'Vibration: Aus', ES: 'Vibración: No', IT: 'Vibrazione: No', NL: 'Trillen: Uit'},
}
# The Players page: 9200 + 10 for each player + what port_player_has (src/wii_kpad.c) says.
LANGS = (EN, FR, DE, ES, IT, NL)
HAS = [('no controller', 'aucune manette', 'kein Controller', 'sin mando', 'nessun controller', 'geen controller'),
       ('GamePad',) * 6,
       ('Wii Remote', 'Télécommande Wii', 'Wii-Fernbedienung', 'Mando de Wii', 'Telecomando Wii', 'Wii Remote'),
       ('Nunchuk',) * 6, ('Classic Controller',) * 6, ('Pro Controller',) * 6]
for _p in range(4):
    for _h, _names in enumerate(HAS):
        ADD[9200 + 10 * _p + _h] = {l: '%s%d%s: %s' % (c, _p + 1, '\u00a0' if l == FR else '', n)
                                    for l, c, n in zip(LANGS, 'PJSJGP', _names)}
# Switching players on and off: 9240 + 10 for each player + what port_player_state says.
STATE = [('On', 'oui', 'An', 'Sí', 'Sì', 'Aan'), ('Off', 'non', 'Aus', 'No', 'No', 'Uit'),
         ('Always on', 'toujours', 'immer an', 'siempre', 'sempre', 'Altijd aan')]
for _p in range(4):
    for _h, _names in enumerate(STATE):
        ADD[9240 + 10 * _p + _h] = {l: '%s%d%s: %s' % (c, _p + 1, '\u00a0' if l == FR else '', n)
                                    for l, c, n in zip(LANGS, 'PJSJGP', _names)}
# The Language page: 9300 + the language of src/loc_hook.c, 10 further for the one shown. The same in every language.
for _i, _name in enumerate(('English', 'Fran\u00e7ais', 'Deutsch', 'Espa\u00f1ol', 'Italiano', 'Nederlands')):
    ADD[9300 + _i] = dict.fromkeys(LANGS, _name)
    ADD[9310 + _i] = dict.fromkeys(LANGS, '> %s <' % _name)
# The GamePad's own screen (src/gx_pad.h)
for _i, _t in enumerate((
        ('Game picture', 'Image du jeu', 'Spielbild', 'Imagen del juego', 'Immagine di gioco', 'Spelbeeld'),
        ('Pause', 'Pause', 'Pause', 'Pausa', 'Pausa', 'Pauze'),
        ('GamePad screen', 'Écran du GamePad', 'GamePad-Anzeige', 'Pantalla del GamePad', 'Schermo del GamePad', 'GamePad-scherm'),
        ('Lums',) * 6, ('Electoons',) * 6,
        ('of', 'sur', 'von', 'de', 'su', 'van'),  # 4 of 6
        ('Found', 'Trouvée', 'Gefunden', 'Encontrado', 'Trovato', 'Gevonden'),  # the skull tooth
        ('Press', 'Appuyez sur', 'Drücke', 'Pulsa', 'Premi', 'Druk op'),
        ('a button', 'un bouton', 'eine Taste', 'un botón', 'un pulsante', 'een knop'))):
    ADD[9320 + _i] = dict(zip(LANGS, _t))
TEXT = {
    4046: {  # "Communications with the Wii Remote have been interrupted."
        EN: 'Communications with the controller have been interrupted.',
        FR: 'La connexion avec la manette a été interrompue.',
        DE: 'Die Verbindung zum Controller wurde unterbrochen.',
        ES: 'Se ha interrumpido la conexión con el mando.',
        IT: 'Il collegamento con il controller si è interrotto.',
        NL: 'De verbinding met de controller is verbroken.',
    },
}

src, dst = sys.argv[1:3]
d = open(src, 'rb').read()
o = 0


def u32():
    global o
    v, = struct.unpack('>I', d[o:o + 4])
    o += 4
    return v


out = bytearray()
nl = u32()
out += struct.pack('>I', nl)
changed = 0
for _ in range(nl):
    lid, cnt = u32(), u32()
    extra = [(sid, t[lid]) for sid, t in sorted(ADD.items()) if lid in t]
    out += struct.pack('>II', lid, cnt + len(extra))
    for _ in range(cnt):
        sid, n = u32(), u32()
        s = d[o:o + n * 2].decode('utf-16-be')
        o += n * 2
        new = TEXT.get(sid, {}).get(lid)
        if new is not None and new != s:
            s = new
            changed += 1
        b = s.encode('utf-16-be')
        out += struct.pack('>II', sid, len(b) // 2) + b
    for sid, t in extra:
        b = t.encode('utf-16-be')
        out += struct.pack('>II', sid, len(b) // 2) + b
        changed += 1
out += d[o:]  # voice table and anything after it, unchanged
open(dst, 'wb').write(out)
print('loc_patch: %d texts replaced or added, %d -> %d bytes' % (changed, len(d), len(out)))
