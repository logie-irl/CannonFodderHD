#!/usr/bin/env python3
"""Make src/english.h: the German version's texts and their English, for
src/translate.c. Run with a memory dump taken at a mission briefing (headless
runner, CF_DUMP) to check every German text is where the table says:

    python3 tools/make_english.py DUMP [DUMP2]

DUMP: in a mission (German texts and the copt picture); DUMP2: at the roll of
honour after a mission (the rankfont picture), for the banners.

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
    out.append('')
    out.append('#define COPT_PICTURE 0x%06X   /* the copt picture: 4 planes of COPT_PLANE bytes, 40 a row */' % COPT)
    out.append('#define COPT_PLANE %d' % PLANE)
    out.append('#define SPRITE_SHEETS 0x%06X  /* pointers to {picture, mask, columns, rows} */' % SHEETS)
    out.append('static const Picture PICTURES[] = {')
    pics = pictures(dump)
    def sig(a):
        v = 2166136261
        for row in a:
            for x in row: v = ((v ^ x) * 16777619) & 0xFFFFFFFF
        return v
    for k, de, en in pics:
        h, w = len(en), len(en[0])
        data = bytes((en[y][x] << 4) | en[y][x + 1] for y in range(h) for x in range(0, w, 2))
        out.append('    {0x%02X, %d, %d, 0x%08Xu, 0x%08Xu,' % (k, w, h, sig(de), sig(en)))
        for i in range(0, len(data), 32):
            out.append('     ' + c(data[i:i + 32]) + ('},' if i + 32 >= len(data) else ''))
    out.append('};')
    if len(sys.argv) > 2:
        dump2 = open(sys.argv[2], 'rb').read()
        out.append('')
        out.append('#define RANKFONT_PICTURE 0x%06X   /* the roll of honour\'s picture: 5 planes of RANKFONT_PLANE bytes */' % RANKFONT)
        out.append('#define RANKFONT_PLANE %d' % RANK_PLANE)
        out.append('static const Banner BANNERS_EN[] = {')
        for row, de, en in banners(dump2):
            out.append('    {%d, 0x%08Xu, 0x%08Xu,' % (row, sig(de), sig(en)))
            data = bytes(en[y][x] for y in range(28) for x in range(224))
            for i in range(0, len(data), 32):
                out.append('     ' + c(data[i:i + 32]) + ('},' if i + 32 >= len(data) else ''))
        out.append('};')
    open('src/english.h', 'w').write('\n'.join(out) + '\n')
    print('%d texts, %d pictures' % (len(T), len(pics)))


# ---- the words drawn as pictures (in the terrain's "copt" picture) ----
# sheet: (table index, German word); each is redrawn in English: fill colour 6
# with an outline of colour 5 and a shadow row under it, as the German letters.
SMALL = {   # the German small letters (7 rows), plus T, Y and G drawn to match
 'R': ["#######..", ".##...##.", ".##...##.", ".######..", ".##..##..", ".##...##.", "###....##"],
 'A': ["...##...", "..####..", "..####..", ".##..##.", ".######.", "##....##", "##....##"],
 'I': ["######", "..##..", "..##..", "..##..", "..##..", "..##..", "######"],
 'N': ["##....##", "###...##", "####..##", "##.##.##", "##..####", "##...###", "##....##"],
 'T': ["########", "##.##.##", "...##...", "...##...", "...##...", "...##...", "..####.."],
 'Y': ["##....##", "##....##", ".##..##.", "..####..", "...##...", "...##...", "..####.."],
 'G': ["..#####.", ".##...##", "##......", "##..####", "##....##", ".##...##", "..#####."],
}

def small_text(word):
    rows = [''] * 7
    for i, ch in enumerate(word):
        g = SMALL[ch]
        for r in range(7): rows[r] += ('..' if i else '') + g[r]
    return rows

def big_text(word, cap, maxw):
    from PIL import Image, ImageDraw, ImageFont
    F = '/usr/share/fonts/truetype/liberation/LiberationSerif-Regular.ttf'
    for size in range(40, 8, -1):
        f = ImageFont.truetype(F, size)
        bb = f.getbbox('H')
        if bb[3] - bb[1] > cap: continue
        w = int(f.getlength(word)) + 2
        if w > maxw: continue
        im = Image.new('L', (w, bb[3] - bb[1] + 1), 0)
        ImageDraw.Draw(im).text((1, -bb[1]), word, font=f, fill=255)
        px = im.load()
        return [''.join('#' if px[x, y] > 110 else '.' for x in range(im.size[0])) for y in range(im.size[1])]

def compose(lines, W, H, gap=1):
    """the lines centred in W x H, as colour numbers: 6 the letters, 5 their edge"""
    fill = [[0] * W for _ in range(H)]
    th = sum(len(l) for l in lines) + gap * (len(lines) - 1)
    y = (H - th) // 2
    for l in lines:
        x0 = (W - len(l[0])) // 2
        for r, row in enumerate(l):
            for c, ch in enumerate(row):
                if ch == '#' and 0 <= y + r < H and 0 <= x0 + c < W: fill[y + r][x0 + c] = 1
        y += len(l) + gap
    out = [[0] * W for _ in range(H)]
    for y in range(H):
        for x in range(W):
            if fill[y][x]: out[y][x] = 6; continue
            near = any(fill[y + dy][x + dx] for dy in (-1, 0, 1) for dx in (-1, 0, 1)
                       if 0 <= y + dy < H and 0 <= x + dx < W)
            above = any(fill[y - 2][x + dx] for dx in (-1, 0, 1) if y >= 2 and 0 <= x + dx < W)
            if near or above: out[y][x] = 5
    return out

COPT = 0x3294A          # the copt picture in memory: 320 wide, 4 planes of 13480 bytes
PLANE = 13480
SHEETS = 0x8DE8E        # the in-game sprite sheets: pointers to {picture, mask, columns, rows}

def pictures(dump):
    import struct
    def sheet(k):
        p = struct.unpack('>I', dump[SHEETS + 4 * k:SHEETS + 4 * k + 4])[0]
        g, m, c, r = struct.unpack('>IIhh', dump[p:p + 12])
        return g, m, c, r
    def pix(a, x, y):
        v = 0
        for pl in range(4): v |= ((dump[a + pl * PLANE + y * 40 + x // 8] >> (7 - x % 8)) & 1) << pl
        return v
    def area(k):
        g, m, c, r = sheet(k)
        return [[pix(g, x, y) for x in range((c - 1) * 16)] for y in range(r)]
    out = []
    # VERSUCH ES / NOCHEINMAL: two sheets side by side, $CA on the left, $CB
    # 64 pixels to its right (sprites 54 apart, and $CB's sheet adds 10): the
    # English is composed across both, then split
    gl, _, cl, rl = sheet(0xCA); gr, _, cr, rr = sheet(0xCB)
    wl, wr = (cl - 1) * 16, (cr - 1) * 16
    screen = compose([small_text('TRY'), small_text('AGAIN')], wl + wr, rl)
    left = [row[0:wl] for row in screen]
    right = [row[wl:wl + wr] for row in screen]
    out.append((0xCA, area(0xCA), left))
    out.append((0xCB, area(0xCB), right))
    g, m, c, r = sheet(0xA0)                      # BEENDET (under MISSION / PHASE)
    out.append((0xA0, area(0xA0), compose([big_text('COMPLETE', 17, (c - 1) * 16 - 4)], (c - 1) * 16, r)))
    g, m, c, r = sheet(0xC1)                      # SPIELENDE
    out.append((0xC1, area(0xC1), compose([big_text('GAME OVER', 14, (c - 1) * 16 - 4)], (c - 1) * 16, r)))
    return out


# ---- the banners over the roll of honour (rankfont picture: 320 x 256, 5 planes
# of 10240 bytes): SIEGREICHE HELDON and IN AUSFUEHRUNG SEINER DIENSTE
# VERSCHWUNDEN, gold (colour 12) on stone. The English is drawn on stone taken
# from the empty stone block in the same picture.
RANKFONT = 0x3294A
RANK_PLANE = 10240
BANNERS = [(186, 'HEROES IN VICTORY'), (214, 'LOST IN SERVICE')]

def banners(dump):
    def pix(x, y):
        v = 0
        for pl in range(5): v |= ((dump[RANKFONT + pl * RANK_PLANE + y * 40 + x // 8] >> (7 - x % 8)) & 1) << pl
        return v
    stone = [[pix(x, y) for x in range(113, 250)] for y in range(18, 39)]
    out = []
    for row, word in BANNERS:
        de = [[pix(x, row + y) for x in range(224)] for y in range(28)]
        en = [[v for v in r] for r in de]
        for y in range(28):                          # the German letters become stone
            for x in range(224):
                if 9 <= de[y][x] <= 16: en[y][x] = stone[y % len(stone)][(x * 7 + y * 3) % len(stone[0])]
        text = big_text(word, 13, 214)
        y0 = (28 - len(text)) // 2
        x0 = (224 - len(text[0])) // 2
        for y, line in enumerate(text):
            for x, ch in enumerate(line):
                if ch == '#': en[y0 + y][x0 + x] = 12
        out.append((row, de, en))
    return out

main()
