#!/usr/bin/env python3
"""Make src/english.h: the German version's texts and their English, for
src/translate.c. Run with a memory dump taken at a mission briefing (headless
runner, CF_DUMP) to check every German text is where the table says:

    python3 tools/make_english.py [DUMP]

The German side is matched byte for byte before anything is changed, so the
table only ever touches the German Amiga version it was made from."""
import sys

# mission and phase names: the English Amiga version's own where known
MISSIONS = ["THE SENSIBLE INITIATION", "ONWARD VIRGIN SOLDIERS", "ANTARCTIC ADVENTURE",
    "SUPA SMASHING NAMTASTIC", "THOSE VICIOUS VIKINGS", "WESTWARD HO", "GREENLAND BLOOD",
    "GUERRILLA WARFARE", "GREAT SCOTT GOOD SHOT", "ONE GIGANTIC DUST BOWL", "JUNGLE MORE JUNGLE",
    "CHILLER THRILLER KILLER", "MORE MOORS", "BOMB ALLEY", "GET ORFF MOI LAND", "GOING UNDERGROUND",
    "THE MOOR THE MERRIER", "UNDERPANTS ELECTRIC", "DIABLO DOWNSTAIRS", "MOORS THE PITY",
    "EXPLORE MY HOLE", "DESERT DISASTER", "MOORS ET MORTEM", "BOMB THE BASE"]
PHASES = ["IT'S A JUNGLE OUT THERE", "BRIDGE OVER THE RIVER PIE", "TRASH ENEMY HQ", "BLAST IT'S COLD",
    "BEACHY HEAD", "PIER PRESSURE", "VILLAGE PEOPLE", "QUICKSAND", "THE VALLEY OF ICE", "BARMY BAZOOKAS",
    "MY BEAUTIFUL SKIDOO", "THE GRAND CANYON", "TRIGGER HAPPY", "THE SLIPPERY STAIRWAY", "RETURN TO REYKJAVIK",
    "EVIL KNIEVEL", "HAVE A NICE TRIP", "BANG BANG YOU'RE DEAD", "DELIVERANCE", "JEEP JUMP", "ROUND THE GARDEN",
    "IN AT THE DEEP END", "SQUARE DANCE", "PENNY FOR THE GUY", "TANKY IN THE MIDDLE", "IF IT MOVES KILL IT",
    "A GOOD HARD TANK", "LORD OF THE FLIES", "WHOPPER CHOPPER", "DONKEYTASTIC", "AN ICICLE MADE FOR TWO",
    "TANK YOU VERY MUCH", "DEATH AND GLORY", "NORTH FACE OF THE TIGER", "RESCUE EL PRESIDENTE",
    "CHILL OUT ICEMAN", "MUCH MUCH MOOR", "IT'S ALL MINE", "SANDY CRACK", "AIRLIFT", "SHEEP DIP",
    "CHOCS AWAY CHAPPIES", "A BRIDGE TOO FAR", "ETON RIFLES", "SEWERS CANAL", "NO WAY IN",
    "TAKE YOUR PARTNERS", "THE SCROUNGERS", "PLENTY OF ROOM", "FRANZ KLAMMER", "THE DOORS", "LOOK OUT",
    "TANK TOP", "TANKTASTIC", "THE GREAT ESCAPE", "WHOOPEEE", "TOO MANY MEN", "ROCKET MAN",
    "RUNNING OUT OF IDEAS", "AND THEY'RE OFF", "GO FOR IT", "SHEEP SHEARER'S DELIGHT", "IRELAND RECORDS",
    "GAWD HELP ME", "CHOPPER CRAZY", "STOP THE PIGEON", "SAVE THAT SCUMBAG", "ONE MAN THREE CHOPPERS",
    "A WATERY GRAVE", "SYSTEM OFF", "STICK EM UP COD BREATH", "DEATHTASTICELASTIC"]

# (address, German as in memory (cp437 bytes), English); mode 'pad': text inside
# a block read in sequence, kept the same length (spaces both sides, it is
# centred) after `prefix` control bytes
T = []
def t(a, de, en, mode='fit', prefix=0): T.append((a, de, en, mode, prefix))

# the credits (intro): a byte or two of layout before each text
for a, de, en, p in [
    (0x9d28c, b'1\xccEin Sensible Software Spiel', 'A Sensible Software Game', 2),
    (0x9d2ac, b'dIN DEN HAUPTROLLEN', 'STARRING', 1),
    (0x9d2c9, b'\xb5als', 'as', 1), (0x9d2e2, b'\xb4als', 'as', 1), (0x9d300, b'\xb4als', 'as', 1),
    (0x9d313, b'dIN WEITEREN ROLLEN', 'CO-STARRING', 1),
    (0x9d336, b'\xb4als', 'as', 1), (0x9d33b, b'\xc8JR aus Dallas', 'JR, Dallas', 1),
    (0x9d356, b'\xb5als', 'as', 1),
    (0x9d368, b'dSPEZIELLE GAST STARS', 'SPECIAL GUEST STARS', 1),
    (0x9d38f, b'\xb4als', 'as', 1),
    (0x9d3b2, b'<Programm Design', 'Program Design', 1),
    (0x9d3c3, b'xGraphisches Design', 'Graphic Design', 1),
    (0x9d402, b'\x1eSound Effekte und Musik', 'Sound Effects and Music', 1),
    (0x9d430, b'\x96Kameramann', 'Cameraman', 1),
    (0x9d473, b'\x14Autos und Stunts', 'Cars and Stunts', 1),
    (0x9d497, b'xKost\x81me', 'Outfits', 1),
    (0x9d4c2, b'\xbeDesigned von', 'Designed by', 1)]:
    t(a, de, en, 'pad', p)

# mission objectives (a table of pointers)
for a, de, en in [
    (0xa4ede, b'ALLE GEGNER AUSSCHALTEN', 'KILL ALL ENEMY'),
    (0xa4ef6, b'GEGNERISCHE GEB\x8eUDE ZERST\x99REN', 'DESTROY ENEMY BUILDINGS'),
    (0xa4f14, b'GEFANGENE BEFREIEN', 'RESCUE ALL HOSTAGES'),
    (0xa4f27, b'BESCH\x9aTZE ALLE ZIVILISTEN', 'PROTECT ALL CIVILIANS'),
    (0xa4f41, b'DEN GEGNERISCHEN ANF\x9aHRER GEFANGENNEHMEN', 'KIDNAP ENEMY LEADER'),
    (0xa4f6a, b'DIEFABRIK  ZERST\x99REN', 'DESTROY FACTORY'),
    (0xa4f7f, b'COMPUTER ZERST\x99REN', 'DESTROY COMPUTER'),
    (0xa4f92, b'DIE ZIVILISTEN NACH HAUSE BRINGEN', 'GET CIVILIAN HOME')]:
    t(a, de, en)

# Boot Hill's score line, the briefing
t(0xa659e, b'  PRO                                 CONTRA', '  HOME                                AWAY')
t(0xa84c2, b'INSTRUKTIONEN', 'OBJECTIVES')
t(0xa84d7, b' VON ', ' OF ')
t(0xa85f0, b'IN DER ', 'WITH ')                       # "WITH 8 MEN YOU MUST"
t(0xa85f8, b' PHASE MUSST DU', ' MEN YOU MUST')
t(0xa8608, b' PHASE MUSST DU', ' MAN YOU MUST')
t(0xa8618, b' REKRUTEN VERBLIEBEN', ' RECRUITS REMAINING')
t(0xa862d, b' REKRUTEN VERBLIEBEN', ' RECRUIT REMAINING')
t(0xa8642, b'DIES IST DEINE LETZTE CHANCE', 'THIS IS YOUR LAST CHANCE')
t(0xa865f, b'BEREIT', 'READY')

# load, save and disk menus
for a, de, en in [
    (0xaa756, b'W\x84HLE EIN FILE', 'CHOOSE A FILE'), (0xaa765, b'SPIELE FORTSETZEN', 'CONTINUE GAME'),
    (0xaa777, b'HOCH', 'UP'), (0xaa77c, b'RUNTER', 'DOWN'),
    (0xaa968, b'LEGE SPIELDISKETTE EIN', 'INSERT YOUR SAVE DISK'),
    (0xaaa82, b'FEHLER BEIM SPEICHERN', 'ERROR SAVING THE GAME'),
    (0xaaa98, b'DEINE DISKETTE MUSS VOR', 'YOUR DISK MUST FIRST BE'),
    (0xaaab0, b'DIESEM SPIEL FORMATIERT WERDEN', 'FORMATTED BY THIS GAME'),
    (0xaaacf, b'GEBE EINEN FILENAMEN EIN', 'TYPE IN A FILE NAME'),
    (0xaabe5, b'SCHUMMELMODUS AKTIVIERT', 'CHEAT MODE ON'),
    (0xaae38, b'LEGE DEINE LEERE DISKETTE', 'PUT YOUR BLANK DISK'),
    (0xaae52, b'IN IRGENDEIN LAUFWERK', 'IN ANY DRIVE'),
    (0xaae72, b'BIST DU WIRKLICH SICHER,', 'ARE YOU REALLY SURE YOU'),
    (0xaae8b, b'DASS DU SIE ZERST\x94REN M\x94CHTEST', 'WANT TO WIPE OUT'),
    (0xaaeaa, b'DER INHALT DIESER DISKETTE', 'THE CONTENTS OF THIS DISK'),
    (0xaaec5, b'JA', 'YES'), (0xaaec8, b'NEIN', 'NO'),
    (0xaaecd, b'FEHLER DEIM FORMATIEREN VERSUCHE', 'FORMAT ERROR. PLEASE TRY'),
    (0xaaeee, b'ES MIT EINER ANDEREN DISKETTE', 'ANOTHER DISK'),
    (0xaaf15, b'BITTE WARTE BIS SIE', 'PLEASE WAIT WHILE'),
    (0xaaf29, b'DEINE', 'YOUR'),
    (0xaaf2f, b'DISKETTE FORMATIERT HABEN', 'DISK IS FORMATTED'),
    (0xab124, b'SPEICHERN', 'SAVE GAME'), (0xab12e, b'FORMATIEREN', 'FORMAT DISK'),
    (0xab13a, b'SPIELE FORTSETZEN', 'CONTINUE GAME'),
    (0xab4e6, b'LEGE', 'INSERT'),
    (0xab4f8, b'CANNON FODDER DISKETTE 1 EIN', 'CANNON FODDER DISK 1'),
    (0xab516, b'CANNON FODDER DISKETTE 2 EIN', 'CANNON FODDER DISK 2'),
    (0xab534, b'CANNON FODDER DISKETTE 3 EIN', 'CANNON FODDER DISK 3')]:
    t(a, de, en)

def main():
    dump = open(sys.argv[1], 'rb').read() if len(sys.argv) > 1 else None
    import struct
    if dump:
        for k, name in enumerate(MISSIONS):
            a = struct.unpack('>I', dump[0xa8932 + 4 * k:0xa8936 + 4 * k])[0]
            T.append((a, dump[a:dump.index(b'\xff', a)], name, 'fit', 0))
        for k, name in enumerate(PHASES):
            a = struct.unpack('>I', dump[0xa8992 + 4 * k:0xa8996 + 4 * k])[0]
            T.append((a, dump[a:dump.index(b'\xff', a)], name, 'fit', 0))
        bad = [x for x in T if dump[x[0]:x[0] + len(x[1])] != x[1] or dump[x[0] + len(x[1])] != 0xff]
        for x in bad: print('not found: %06x %r' % (x[0], x[1]), file=sys.stderr)
        if bad: sys.exit(1)
    else:
        sys.exit('give a dump: the mission and phase names are found through their pointer tables')
    def c(b): return '"' + ''.join(chr(x) if 32 <= x < 127 and x not in (34, 92) else '\\x%02X""' % x for x in b) + '"'
    out = ['/* made by tools/make_english.py: the German version\'s texts in English */',
           'static const Text TEXTS[] = {']
    for a, de, en, mode, p in T:
        en_b = en.encode('ascii')
        if mode == 'pad':
            n = len(de) - p
            assert len(en_b) <= n, en
            left = (n - len(en_b)) // 2
            en_b = de[:p] + b' ' * left + en_b + b' ' * (n - len(en_b) - left)
            assert len(en_b) == len(de)
        out.append('    {0x%06X, %d, %s, %s},' % (a, len(de), c(de), c(en_b)))
    out.append('};')
    open('src/english.h', 'w').write('\n'.join(out) + '\n')
    print('%d texts' % len(T))

main()
