"""The campaign loaded, with its purchase set-ups (logistics\\logcampaign.cpp, docs/logistics.md, L14): Logistics::loadCampaign
(0x006f4de0) with setUpCampaignPurchasing (0x006f1bc0), setUpPurchasing (0x006f28a0) and setUpOldPurchasing (0x006f31c0)
against the original x86 running the real functions, on test_logistics_switch.py's world (the screens, the force lists,
the profiles, the briefing screen).

    python3 -I tests/differential/test_logistics_campaign.py [rounds] [seed]

Each round makes the L13 world, then calls loadCampaign on a campaign packet file written for the round (the campaign FIT
as packet 0, the warriors', mechs' and vehicles' profile FITs as packets, the purchase FIT last), with the master mission
file, the purchase FITs, allcomp.fit and, when the campaign file names no mission number, the previous mission's results
packet file. The purchase lists (PurMechList, PurVehicleList, PurPilotList), the lab and purchase screens' blocks,
setUpMPPurchasing, saveCampaign and Mission::initAgain are stand-ins on both sides that log their calls; the pilot list is
a table of records. After each call: its result, the calls logged, the six force lists (every field), the inventory and the
purchase components, and the globals the functions set. Each round also calls Logistics::setUpMPPurchasing (0x006f2080,
MC1-284) itself twice, on a purchase file with gifts, and compares the same.
"""
import ctypes
import random
import struct
import re
import shutil
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import test_logistics_brief as tbr  # noqa: E402
import test_logistics_briefscreen as tbs  # noqa: E402
import test_logistics_inventory as ti  # noqa: E402
import test_logistics_pilots as tp  # noqa: E402
import test_logistics_switch as sw  # noqa: E402
from winfiles import fst_entries  # noqa: E402
from heaps import s32  # noqa: E402
from original import Original, finish  # noqa: E402
from test_widgets import Fail, u  # noqa: E402

I32, S = ctypes.c_int32, ctypes.c_char_p
LOAD_CAMPAIGN = 0x006f4de0
LOAD_QUICK = 0x006f48c0
FIT_CTOR, FIT_OPEN, FIT_DTOR_SLOT = 0x00649090, 0x00649ed0, 0
SOLO, LAST_STATE, MISSION_NAME, CUR_PLANET, SAVE_PATH, OBJECT_PATH, WARRIOR_PATH = (
    0x0080865c, 0x00808640, 0x007a54ac, 0x00807fe8, 0x007aa828, 0x007942ec, 0x007aa924)
PUR_MECH = {'new': 0x0071faf0, 'destroy': 0x0071fb10, 'init': 0x0071fb00, 'add': 0x007209e0, 'mod': 0x00720b40}
PUR_VEHICLE = {'new': 0x00722d60, 'destroy': 0x00722d80, 'init': 0x00722d70, 'add': 0x00722f00, 'mod': 0x00722e60}
PUR_PILOT = {'destroy': 0x00726960, 'add': 0x007269d0, 'status': 0x00726f00, 'info': 0x00726f40}
PANES = {0x00709040: 116, 0x00708e40: 117, 0x00709660: 118, 0x00709840: 119, 0x00709a50: 120, 0x00709750: 121}
MECH_REPAIR_INIT, MECH_INV_INIT = 0x00715f20, 0x006d4720
MP_PURCHASING, SAVE_CAMPAIGN, INIT_AGAIN = 0x006f2080, 0x006f4dc0, 0x0072a7a0
SIGS = {
    'probe_c14_hooks': ([], None), 'probe_c14_blocks': ([], None), 'probe_c14_netgone': ([], None), 'probe_c14_quick': ([S], None), 'probe_c14_wipe': ([], None), 'probe_c14_reset': ([], None), 'probe_c14_str': ([I32, S], None),
    'probe_c14_set': ([I32, I32], None), 'probe_c14_scenarios': ([S, I32], None), 'probe_c14_call': ([I32, I32], I32),
    'probe_c14_dump': ([ctypes.POINTER(I32), I32], I32), 'probe_c14_inv': ([I32, ctypes.POINTER(I32), I32], I32),
    'probe_c14_desc': ([S, I32], None), 'probe_c14_mp': ([S], None),
}
NAME = 'camp'


def fit(blocks):
    return sw.fit(blocks)


class Campaign(sw.Switch):
    def __init__(self):
        super().__init__()
        o, p = self.o, self.probe
        for name, (args, res) in SIGS.items():
            fn = getattr(p, name)
            fn.argtypes, fn.restype = args, res
        p.probe_c14_hooks()
        made = random.Random(241)
        for name in ('mcxcard0', 'mcxcard6'):
            self.tga(Path(self.art_dir.name) / 'logart' / f'{name}.tga', 0xb0, 0x70, made)
        import packfiles

        def fatal(o_):
            from unicorn.x86_const import UC_X86_REG_ESP
            esp = o_.uc.reg_read(UC_X86_REG_ESP)
            words = [o_.r32(esp + 4 * k) for k in range(80)]
            near = [hex(w) for w in words if 0x600000 <= w < 0x780000]
            raise SystemExit(f'FAIL: the original called Fatal({bytes(self.text(o_.arg(1))[1:]).decode("latin-1")!r}) stack {near}')
        o.stub_function(packfiles.FATAL, fatal)
        self.recs = []
        self.seen.update(calls=0, results=0, olds=0, gifts=0, packets=0, planets=0, fromstart=0, keeps=0, quick=0, mp=0)

        def log(code, *fields):
            def fn(o_):
                self.l12log.append(code)
                for f in fields:
                    f(o_)
                return 0
            return fn

        def text(at):
            return self.text(at)
        o.stub_function(tp.A_DTOR, lambda o_: 0, 0)
        o.stub_function(MECH_REPAIR_INIT, lambda o_: (o_.write(o_.ecx + 4, bytes(0x580)), 0)[1], 4)

        def vehicle_repair_init(o_):
            o_.write(o_.ecx + 4, bytes(0x4dc))
            self.log += [3, s32(o_.r32(o_.arg(0) + 0x1c))]
            return 0
        o.stub_function(tp.INIT_V_REPAIR, vehicle_repair_init, 4)
        o.stub_function(MECH_INV_INIT, self.mech_inv_init, 4)
        for addr in (0x00716180, 0x006d4770):
            o.stub_function(addr, lambda o_: 0, 0)
        for addr in (0x0071b3e0, 0x0071b940):
            o.stub_function(addr, lambda o_: 0, 4)
        for table, base in ((PUR_MECH, 100), (PUR_VEHICLE, 106)):
            o.stub_function(table['new'], lambda o_, c=base: (self.l12log.append(c), o_.ecx)[1], 0)
            o.stub_function(table['destroy'], lambda o_, c=base: (self.l12log.append(c + 1), 0)[1], 0)
            o.stub_function(table['init'], lambda o_, c=base: (self.l12log.append(c + 3), 0)[1], 0)
        o.stub_function(PUR_MECH['add'], lambda o_: (self.l12log.extend(
            [104] + text(o_.arg(0)) + [s32(o_.arg(1))] + text(o_.arg(2)) + [s32(o_.arg(3))] + text(o_.arg(4)) + [s32(o_.arg(5))]), 0)[1], 24)
        o.stub_function(PUR_MECH['mod'], lambda o_: (self.l12log.extend(
            [105] + text(o_.arg(0)) + [s32(o_.arg(1)), s32(o_.arg(2)), s32(o_.arg(3))]), 0)[1], 16)
        o.stub_function(PUR_VEHICLE['add'], lambda o_: (self.l12log.extend([110] + text(o_.arg(0)) + [s32(o_.arg(1))]), 0)[1], 8)
        o.stub_function(PUR_VEHICLE['mod'], lambda o_: (self.l12log.extend([111] + text(o_.arg(0)) + [s32(o_.arg(1))]), 0)[1], 8)
        o.stub_function(PUR_PILOT['destroy'], self.pilots_destroy, 0)
        o.stub_function(PUR_PILOT['add'], self.pilots_add, 8)
        o.stub_function(PUR_PILOT['status'], self.pilots_status, 8)
        o.stub_function(PUR_PILOT['info'], self.pilots_info, 8)
        for addr, code in PANES.items():
            if code == 116:
                o.stub_function(addr, lambda o_, c=code: (self.l12log.extend([c, self.kind14(o_.ecx), s32(o_.arg(0))]), 0)[1], 4)
            else:
                o.stub_function(addr, lambda o_, c=code: (self.l12log.extend([c, self.kind14(o_.ecx)]), 0)[1], 0)
        self.real_mp = False
        o.stub_function(MP_PURCHASING, lambda o_: (self.l12log.extend([122] + text(o_.arg(0))), 0)[1], 4, when=lambda o_: not self.real_mp)
        o.stub_function(SAVE_CAMPAIGN, lambda o_: (self.l12log.extend([123] + text(o_.arg(0))), 0)[1], 4)
        o.stub_function(INIT_AGAIN, lambda o_: (self.l12log.extend([124] + text(o_.arg(0))), 0)[1], 4)

    def orig_dump(self, *args):
        """Brief's dump of the briefing screen (no argument) and Inventory's of an inventory list (the vehicles' dumps)."""
        if args:
            return ti.Inventory.orig_dump(self, *args)
        return super().orig_dump()

    def mech_inv_init(self, o_):
        o_.u32(o_.ecx + 0x4c0, self.counter)
        self.counter += 1
        return 0

    def kind14(self, screen):
        return {0: 0, self.purchase: 1, self.lab: 2}.get(screen, 3)

    # --- the pilot list: records of 0x150 bytes (descIndex +0x134, status +0x13c), the count at +4 ---
    def pilots_destroy(self, o_):
        self.l12log.append(112)
        self.recs = []
        o_.u32(o_.ecx + 4, 0)
        return 0

    def pilots_add(self, o_):
        name = bytes(self.text(o_.arg(0))[1:]).decode('latin-1')
        self.l12log.append(113)
        self.l12log.extend(self.text(o_.arg(0)))
        self.l12log.append(s32(o_.arg(1)))
        rec = o_.alloc(0x150)
        o_.write(rec, bytes(0x150))
        o_.u32(rec + 0x134, self.desc.get(name, -1) & 0xffffffff)
        o_.u32(rec + 0x13c, o_.arg(1))
        self.recs.append(rec)
        o_.u32(o_.ecx + 4, len(self.recs))
        return 0

    def pilots_status(self, o_):
        self.l12log.extend([114, s32(o_.arg(0)), s32(o_.arg(1))])
        for rec in self.recs:
            if o_.r32(rec + 0x134) == o_.arg(0):
                o_.u32(rec + 0x13c, o_.arg(1))
        return 0

    def pilots_info(self, o_):
        self.l12log.extend([115, s32(o_.arg(0))])
        o_.u32(o_.arg(1), self.recs[s32(o_.arg(0))])
        return 0

    # --- the files ---
    def packets(self, path, texts):
        p = self.probe
        pak = p.probe_pak_new()
        p.probe_pak_create(pak, str(path).encode())
        p.probe_pak_reserve(pak, len(texts), 1)
        for c, text in enumerate(texts):
            data = text if isinstance(text, bytes) else text.encode('latin-1')
            p.probe_pak_write(pak, c, data, len(data), 0)
        p.probe_pak_close(pak)
        p.probe_pak_delete(pak)
        self.seen['packets'] += len(texts)

    def ensure_desc(self, text, r):
        """A warrior's profile with a DescIndex (the purchase set-ups read it)."""
        if 'DescIndex' not in text:
            text = text.replace('[General]\r\n', f'[General]\r\nl DescIndex = {r.choice((0, 5, 40, 100, 159, -1))}\r\n', 1)
        return text

    def make_files(self, r, mission_number, results):
        """The files of one call; returns what the call needs."""
        o = self.o
        d = self.dir
        # The warriors' profile files with a DescIndex each; their numbers for the pilot list's stand-in.
        self.desc = {}
        for k in range(12):
            text = self.ensure_desc((d / f'w{k}.fit').read_bytes().decode('latin-1'), r)
            (d / f'w{k}.fit').write_bytes(text.encode('latin-1'))
            self.desc[f'w{k}'] = s32(int(re.search(r'DescIndex = (-?\d+)', text).group(1)) & 0xffffffff)
            self.probe.probe_c14_desc(f'w{k}'.encode(), self.desc[f'w{k}'])
        def mark(text, kind):
            """A packet's profile differs from the file's of the same name (a * ends one of its texts)."""
            if kind == 'warrior':
                return re.sub(r'(?m)^st Name = "(.*)"', lambda m: f'st Name = "{m.group(1)}*"', text, count=1)
            if kind == 'vehicle':
                return re.sub(r'(?m)^st Crew = "(.{0,6}).*"', lambda m: f'st Crew = "{m.group(1)}*"', text, count=1)
            return re.sub(r'(?m)^st icon = "(.*)"', lambda m: f'st icon = "{m.group(1)}*"', text, count=1)
        names = {'mech': [f'm{k}' for k in range(12)], 'vehicle': self.vnames, 'warrior': self.wnames}
        text_of = {k: (d / f'{k}.fit').read_bytes().decode('latin-1') for k in names['mech'] + names['vehicle'] + names['warrior']}
        pilot_no = [0]
        used = set()

        def mech_text(name, assigned=None):
            t = text_of[name]
            if results:
                t = re.sub(r'(?m)^b NotMineYet = .*\r?\n', '', t)
                t = re.sub(r'(?m)^l Pilot = .*\r?\n', '', t)
                t = t.replace('[General]\r\n', f'[General]\r\nl Pilot = {pilot_no[0]}\r\n', 1)
                pilot_no[0] += 1
            if assigned is not None:
                t = re.sub(r'(?m)^b Assigned = .*\r?\n', '', t)
                t = t.replace('[General]\r\n', f'[General]\r\nb Assigned = {assigned}\r\n', 1)
            return mark(t, 'mech')
        packets = []

        def add_packet(text):
            packets.append(text)
            return len(packets)  # PacketNum + 1 is its packet number: the FIT is packet 0
        campaign = ['FITini']
        general = [('st', 'purchaseFile', 'pf')]
        if not results:
            general.append(('l', 'MissionNumber', mission_number))
        blocks = [('General', general), ('ResourcePoints', [('ul', 'numPoints', r.choice((0, 1, 500, 3200, 99999)))])]
        if r.random() < 0.7:
            blocks.append(('Planet', [('l', 'Setting', r.choice((0, 1)))]))
        nwarriors = r.choice((0, 1, 3, 5))
        points = blocks[1][1][0][2]
        entries = []
        if nwarriors or r.random() < 0.3:
            for i in range(nwarriors):
                if r.random() < 0.5:
                    entries.append((f'Warrior{i}', [('st', 'Profile', r.choice(names['warrior']))]))
                else:
                    pkt = add_packet(mark(text_of[r.choice(names['warrior'])], 'warrior')) - 1
                    entries.append((f'Warrior{i}', [('ul', 'PacketNum', pkt)]))
            blocks.append(('Warriors', [('ul', 'NumWarriors', nwarriors)]))
            blocks += entries
        base = nwarriors if nwarriors or any(b[0] == 'Warriors' for b in blocks) else points
        nass = r.choice((4, 5)) if results else r.choice((0, 0, 1, 2))
        if nass:
            blocks.append(('AssWarriors', [('ul', 'NumAssWarriors', nass)]))
            for i in range(nass):
                if not results and r.random() < 0.4:
                    blocks.append((f'Warrior{base + i}', [('st', 'Profile', r.choice(names['warrior']))]))
                else:
                    pkt = add_packet(mark(text_of[r.choice(names['warrior'])], 'warrior')) - 1
                    blocks.append((f'Warrior{base + i}', [('ul', 'PacketNum', pkt)]))
        nmechs = r.choice((0, 1, 2, 4))
        if True:
            blocks.append(('Mechs', [('ul', 'NumMechs', nmechs)]))
            for i in range(nmechs):
                keys = [('l', 'NumAvailable', r.choice((1, 1, 2, 3, 0)))] if r.random() < 0.8 else []
                if r.random() < 0.5:
                    blocks.append((f'Mech{i}', [('st', 'Profile', r.choice(names['mech']))] + keys))
                else:
                    pkt = add_packet(mech_text(r.choice(names['mech']))) - 1
                    blocks.append((f'Mech{i}', [('ul', 'PacketNum', pkt)] + keys))
        base = nmechs
        nass = r.choice((0, 1)) if results else r.choice((0, 0, 1, 2))
        if nass:
            blocks.append(('AssMechs', [('ul', 'NumAssMechs', nass)]))
            for i in range(nass):
                if not results and r.random() < 0.4:
                    blocks.append((f'Mech{base + i}', [('st', 'Profile', r.choice(names['mech']))]))
                else:
                    pkt = add_packet(mech_text(r.choice(names['mech']))) - 1
                    blocks.append((f'Mech{base + i}', [('ul', 'PacketNum', pkt)]))
        nvehicles = r.choice((0, 1, 2, 4))
        if nvehicles or r.random() < 0.3 or True:
            blocks.append(('Vehicles', [('ul', 'NumVehicles', nvehicles)]))
            for i in range(nvehicles):
                keys = [('l', 'NumAvailable', r.choice((1, 1, 2, 3, 0)))] if r.random() < 0.8 else []
                if r.random() < 0.5:
                    blocks.append((f'Vehicle{i}', [('st', 'Profile', r.choice(names['vehicle']))] + keys))
                else:
                    pkt = add_packet(mark(text_of[r.choice(names['vehicle'])], 'vehicle')) - 1
                    blocks.append((f'Vehicle{i}', [('ul', 'PacketNum', pkt)] + keys))
        base = nvehicles
        nass = r.choice((0, 0, 1, 2))
        if nass:
            blocks.append(('AssVehicles', [('ul', 'NumAssVehicles', nass)]))
            for i in range(nass):
                if r.random() < 0.4:
                    blocks.append((f'Vehicle{base + i}', [('st', 'Profile', r.choice(names['vehicle']))]))
                else:
                    pkt = add_packet(mark(text_of[r.choice(names['vehicle'])], 'vehicle')) - 1
                    blocks.append((f'Vehicle{base + i}', [('ul', 'PacketNum', pkt)]))
        blocks += self.components_blocks(r, 'Components', 'NumComponents')
        campaign = fit(blocks).decode('latin-1')
        self.last_fit = campaign
        purchase = self.purchase_data(r, gifts=False)
        self.packets(self.dir / 'orig' / 'save' / f'{NAME}.pkk', [campaign] + packets + [purchase])
        shutil.copyfile(self.dir / 'orig' / 'save' / f'{NAME}.pkk', self.dir / 'port' / 'save' / f'{NAME}.pkk')
        # The previous mission's results.
        if results:
            rb = [('General', [('st', 'purchaseFile', 'pf')]), ('ResourcePoints', [('ul', 'numPoints', r.choice((0, 100, 2500)))])]
            rpackets = []
            nw = r.choice((0, 1, 3))
            if nw or r.random() < 0.3:
                rb.append(('Warriors', [('ul', 'NumWarriors', nw)]))
                for i in range(nw):
                    rpackets.append(mark(text_of[r.choice(names['warrior'])], 'warrior'))
                    rb.append((f'Warrior{i}', [('ul', 'PacketNum', len(rpackets) - 1)]))
            nm = r.choice((0, 1))
            if nm or r.random() < 0.3:
                rb.append(('Mechs', [('ul', 'NumMechs', nm)]))
                for i in range(nm):
                    rpackets.append(mech_text(r.choice(names['mech']), r.choice(('TRUE', 'FALSE'))))
                    rb.append((f'Mech{i}', [('ul', 'PacketNum', len(rpackets) - 1)]))
            rb += self.components_blocks(r, 'Components', 'NumComponents')
            self.packets(self.dir / 'orig' / 'save' / 'scenario.pkk', [fit(rb).decode('latin-1')] + rpackets)
            shutil.copyfile(self.dir / 'orig' / 'save' / 'scenario.pkk', self.dir / 'port' / 'save' / 'scenario.pkk')
            self.seen['results'] += 1
        # The purchase files, the master mission file, allcomp.fit.
        for name in ('pf', 'old1', 'old2'):
            (d / f'{name}.fit').write_bytes(self.purchase_file(r, name).encode('latin-1'))
        for name in ('mechcmdr1', 'xmechcmdr1', f'campaign{NAME}', 'xmaster'):
            op = [(f'Scenario{k}Operation', r.randrange(0, 9)) for k in range(8)]
            mi = [(f'Scenario{k}Mission', r.randrange(0, 9)) for k in range(8)]
            (d / f'{name}.fit').write_bytes(fit([('OpInfo', [('l', k, v) for k, v in op + mi])]))
        (d / 'allcomp.fit').write_bytes(fit(self.components_blocks(r, 'Components', 'NumComponents', allcomp=True)))
        for kind in ('m', 'v'):
            for k in range(12):
                (d / f'pv{kind}{k}.fit').write_bytes(text_of[f'{kind}{k}'].encode('latin-1'))

    def components_blocks(self, r, block, count_key, allcomp=False):
        ids = self.ids[:20]
        n = r.choice((0, 1, 3, 6)) if not allcomp else r.choice((1, 3, 6))
        blocks = [(block, [('ul', count_key, n)])]
        for i in range(n):
            keys = [('uc', 'ComponantID', r.choice(ids))]
            if not allcomp:
                keys.append(('l', 'NumAvailable', r.choice((0, 1, 4, 20))))
            blocks.append((f'Componant{i}', keys))
        return blocks

    def purchase_data(self, r, gifts):
        nm, nv, nc, nw = r.choice((0, 1, 3)), r.choice((0, 1, 2)), r.choice((0, 2, 4)), r.choice((0, 1, 3))
        ngifts = r.choice((0, 0, 1, 3)) if gifts else 0
        header = [('l', 'NumMechs', nm), ('l', 'NumVehicles', nv), ('l', 'NumComponants', nc), ('l', 'NumWarriors', nw)]
        if gifts or r.random() < 0.3:
            header.append(('l', 'NumGifts', ngifts))
        blocks = [('Header', header)]
        for i in range(ngifts):
            kind = r.choice('MMVX')
            keys = [('st', 'GiftType', kind), ('l', 'NumAvailable', r.choice((0, 1, 2))),
                    ('st', 'Filename', f'{kind.lower() if kind != "X" else "m"}{r.randrange(12)}')]
            if r.random() < 0.5:
                keys.append(('b', 'Required', r.choice(('TRUE', 'FALSE'))))
            blocks.append((f'Gift{i}', keys))
            self.seen['gifts'] += 1
        for i in range(nm):
            keys = []
            for t in 'AJW':
                if i == nm - 1 or r.random() < 0.8:  # (the first block read sets all three: the originals' locals start as stack leftovers)
                    keys += [('l', f'Type{t}Available', r.choice((0, 1, 2, 5))), ('st', f'Type{t}File', r.choice(('mad', 'cat', 'hunter', 'x1')))]
            blocks.append((f'Mech{i}', keys))
        for i in range(nv):
            blocks.append((f'Vehicle{i}', [('l', 'NumAvailable', r.choice((0, 1, 4))), ('st', 'Filename', r.choice(('tank', 'van', 'apc')))]))
        for i in range(nc):
            blocks.append((f'Componant{i}', [('uc', 'ComponantID', r.choice(self.ids[:20])), ('l', 'NumAvailable', r.choice((0, 2, 9)))]))
        for i in range(nw):
            blocks.append((f'Warrior{i}', [('st', 'Profile', r.choice(self.wnames)), ('l', 'Status', r.choice((0, 1, 2, 3, 4)))]))
        return fit(blocks).decode('latin-1')

    def purchase_file(self, r, name):
        """The mission's purchase file (costs, pilots, briefing, a block for each mission number) or an old one."""
        if name != 'pf':
            return self.purchase_data(r, gifts=False)
        blocks = [('PurchaseCosts', [('l', 'Armor', r.randrange(0, 90)), ('l', 'Internal', r.randrange(0, 90)),
                                     ('l', 'Engine', r.randrange(0, 90)), ('f', 'clan', round(r.uniform(0, 3), 2))]),
                  ('PilotCosts', [('l', 'Green', r.randrange(0, 900)), ('l', 'Regular', r.randrange(0, 900)),
                                  ('l', 'Veteran', r.randrange(0, 900)), ('l', 'Elite', r.randrange(0, 900))])]
        if r.random() < 0.6:
            blocks.append(('CampaignBriefing', [('st', 'Filename', r.choice(('intro', 'a' * 38)))]))
        for k in range(8):
            keys = [('st', 'PurchaseFile', r.choice(('old1', 'old2')))]
            if r.random() < 0.6:
                keys.append(('st', 'OperationCinema', r.choice(('cine1', 'c' * 38))))
            if r.random() < 0.6:
                keys.append(('l', 'AutoPlay', r.choice((0, 1))))
            if r.random() < 0.7:
                keys.append(('l', 'Operation', r.choice((0, 6))))
            blocks.append((f'Mission{k}', keys))
        return fit(blocks).decode('latin-1')

    # --- the compare ---
    def orig_dump14(self):
        o, lg = self.o, self.logistics
        r = lambda a: s32(o.r32(a))  # noqa: E731

        def text_ptr(addr):
            if addr == 0:
                return [-1]
            raw = self.text_at(addr, 0x400)
            return [len(raw)] + raw
        mech = self.mission
        plist = o.r32(lg + 0x210)
        v = [r(lg + 0xc), r(lg + 0x494), r(lg + 0x498), r(lg + 0x49c), r(lg + 0x4a0), r(lg + 0x4a4), r(lg + 0x4a8), r(lg + 0x4ac),
             r(lg + 0x508), r(lg + 0x18c0), r(tbs.RESOURCE), r(CUR_PLANET), r(mech + 0x20), r(mech + 0x14), r(lg + 0x1900),
             int(o.r32(lg + 0x208) != 0), int(o.r32(lg + 0x20c) != 0), r(plist + 4) if plist else -1, r(lg + 0x18bc),
             r(tbr.CUR_TON), r(lg + 0x4b0)]
        for i in range(24):
            v.append(r(lg + 0x2a0 + 4 * i))
        raw = self.text_at(lg + 0x10, 0x100)
        v += [len(raw)] + raw
        v += text_ptr(o.r32(lg + 0x18b4))
        v += text_ptr(o.r32(lg + 0x18b8))
        raw = self.text_at(MISSION_NAME, 80)
        v += [len(raw)] + raw
        for rec in self.recs:
            v += [r(rec + 0x134), r(rec + 0x13c)]
        for off, nxt, rep in ((0x1c4, 0x254, 0x244), (0x1cc, 0x254, 0x244), (0x1c8, 0xcc, 0xc0), (0x1d0, 0xcc, 0xc0)):
            a = o.r32(o.r32(lg + off))
            while a:
                block = o.r32(a + rep)
                v.append(r(block + 0x4bc) if block else -1)
                a = o.r32(a + nxt)
        return v

    def drop14(self):
        """drop13 less the network window loadCampaign deleted."""
        o, p, lg = self.o, self.probe, self.logistics
        for obj in (self.ticker, self.chat):
            parent = o.r32(obj + 0x474)
            if parent:
                self.vslot(parent, sw.VT_REMOVE_CHILD, obj)
        p.probe_s13_detach()
        for k, scr in enumerate((self.main, self.purchase, self.lab, self.chat)):
            o.call(o.r32(o.r32(scr)), ecx=scr, stack_args=(1,))
            p.probe_s13_free(k)
        p.probe_s13_free(4)
        for k, port in enumerate((self.from_port, self.to_port)):
            o.call(o.r32(o.r32(port) + 4), ecx=port)
            o.call(0x00710590, stack_args=(port,))
            p.probe_s13_free(5 + k)
        for off, val in self.kept13.items():
            o.u32(lg + off, val)

    def finish14(self, rnd):
        """finish_round less the boxes of the force the call destroyed."""
        o, p = self.o, self.probe
        for kind in (0, 1):
            nodes = []
            a = o.r32(self.mlists[self.mech_handles[1]]) if kind == 0 else o.r32(self.lists[1][self.vehicle_handles[1]])
            while a:
                nodes.append(a)
                a = o.r32(a + (0x254 if kind == 0 else 0xcc))
            for item in nodes:
                for off in ((0x24c, 0x90) if kind == 0 else (0xc8, 0x90)):
                    b = o.r32(item + off)
                    if b:
                        parent = o.r32(b + 0x474)
                        if parent:
                            self.vc(parent, 0x2c, b)
                        self.vc(b, 0, 1)
                        o.u32(item + off, 0)
        o.u32(self.scr + 0x4fc, 0)
        p.probe_bs_free()
        self.last = None

    def normalize(self, quick=False):
        """The bytes the original's adds leave as they were in the heap, set as the port's adds set them (docs/fixes.md)."""
        o = self.o
        for a in self.all_nodes(0):
            if not quick or o.r32(a + 0x90) > 1:
                o.u32(a + 0x90, 0)
            name = o.r32(a + 0x14)
            if name and b'*' in bytes(self.text_at(name, 0x400)):
                o.write(a, bytes(12))
            else:
                o.write(a, bytes(self.text_at(a, 12))[:11].ljust(12, b'\0'))
        for a in self.all_nodes(1):
            o.u32(a + 0x20, 0)
            if b'*' in bytes(self.text_at(a + 0x9c, 9)):
                o.write(a + 4, bytes(12))
            else:
                o.write(a + 0xd, bytes(3))
        for h in self.mech_handles:
            a = o.r32(self.mlists[h])
            while a:
                o.write(a + 0x1d0, b'\xff' * 0x60)
                name = o.r32(a + 0x28)
                if name and b'*' in bytes(self.text_at(name, 0x400)):
                    o.write(a + 4, bytes(12))
                o.u32(a + 0x240, 0)
                a = o.r32(a + 0x254)

    def cmp14(self, what, pixels=True):
        o, p, lg = self.o, self.probe, self.logistics
        self.normalize(not pixels)
        if pixels:
            self.cmp12(what, heap=True)
        else:
            saved = self.pixels_of, p.probe_s12_pixels
            self.pixels_of, p.probe_s12_pixels = (lambda fs: None), (lambda buf: -1)
            try:
                self.cmp12(what, heap=True)
            finally:
                del self.pixels_of
                p.probe_s12_pixels = saved[1]
        out = (I32 * 20000)()
        n = p.probe_c14_dump(out, 20000)
        got, want = list(out[:n]), self.orig_dump14()
        if got != want:
            k = next((j for j in range(min(len(got), len(want))) if got[j] != want[j]), min(len(got), len(want)))
            self.fail(f'{what}: the globals differ at {k}: port {got[max(0, k - 3):k + 4]}, original {want[max(0, k - 3):k + 4]}')
        for which, off in ((0, 0x214), (1, 0x218)):
            n = p.probe_c14_inv(which, out, 20000)
            got = list(out[:n])
            lst = o.r32(lg + off)
            want = ti.Inventory.orig_dump(self, lst) if lst else [-99]
            if got != want:
                k = next((j for j in range(min(len(got), len(want))) if got[j] != want[j]), min(len(got), len(want)))
                self.fail(f'{what}: the {"inventory" if which == 0 else "purchase components"} differ at {k}: port '
                          f'{got[max(0, k - 4):k + 4]}, original {want[max(0, k - 4):k + 4]}')
        for h in self.warrior_handles:
            tp.Pilots.check(self, 0, h, what)
        for h in self.vehicle_handles:
            tp.Pilots.check(self, 1, h, what)
        saved, self.log = self.log, []
        for h in self.mech_handles:
            self.check_mechs(h, what)
        self.log = saved

    def quick14(self, r, rnd, k):
        """Logistics::loadQuickStart on a FIT of the quick start's units."""
        o, p, lg = self.o, self.probe, self.logistics
        what = f'round {rnd} quick start {k}'
        names = {'mech': [f'm{i}' for i in range(12)], 'vehicle': self.vnames, 'warrior': self.wnames}
        team = r.choice((0, 1, 2))
        self.mp_world(True, team, 1, b'Alpha', r)
        side = int(team != 1)
        slots = [r.choice((0, 1, 1, 1)) for _ in range(12)]
        for i, flag in enumerate(slots):
            o.u32(lg + 0x240 + 4 * i, flag)
            p.probe_bs_set(3, i, flag)
        lines = ['FITini']
        if r.random() < 0.3:
            lines += ['[HammerDown1]', 'l x = 1']
        lines.append(f'[Side{side}Units]')
        for i in range(12):
            unit = r.choice((0, 1, 2, 3, 4, 5))
            lines.append(f'ul Slot{i}UnitData = {r.choice((0, 1, 1, 1))}')
            lines.append(f'ul Slot{i}Type = {unit}')
            if unit < 3:
                lines.append(f'st Slot{i}UnitProfile = "{r.choice(names["mech"])}"')
                lines.append(f'st Slot{i}PilotProfile = "{r.choice(names["warrior"])}"')
            else:
                lines.append(f'st Slot{i}UnitProfile = "{r.choice(names["vehicle"])}"')
        lines.append('FITend')
        art = Path(self.art_dir.name)
        for name in names['warrior']:
            for picture in re.findall(r'(?m)^st Picture = "(.*)"', (self.dir / f'{name}.fit').read_text(encoding='latin-1')):
                if picture and not (art / picture).exists():
                    head = bytearray(18)
                    head[1], head[2], head[16] = 1, 1, 8
                    struct.pack_into('<HHBhhhh', head, 3, 0, 256, 24, 0, 0, 0x19, 0x1e)
                    made = random.Random(7)
                    (art / picture).write_bytes(bytes(head) + bytes(made.randrange(256) for _ in range(768 + 0x19 * 0x1e)))
        path = self.dir / 'orig' / 'qs.fit'
        path.write_bytes('\r\n'.join(lines).encode('latin-1') + b'\r\n')
        self.set_global(tbr.CUR_TON, r.choice((0, 0, 30)), 0)
        self.set_global(tbr.MAX_TON, r.choice((100000, 100000, 60, 150)), 1)
        o.u32(lg + 0x18bc, 0)
        p.probe_c14_set(12, 0)
        p.probe_c14_reset()
        self.recs = []
        fit = o.alloc(0x400)
        o.call(FIT_CTOR, ecx=fit)
        o.call(FIT_OPEN, ecx=fit, stack_args=(self.cstr(str(path)), 1, 0x32))
        o.call(LOAD_QUICK, ecx=lg, stack_args=(fit,))
        p.probe_c14_quick(str(path).encode())
        self.seen['quick'] += 1
        self.mp_world(False, 0, 1, b'Alpha', r)
        # The new mechs' conditions are heap leftovers in the original, drawn into the blocks as they are made: no pixels.
        self.cmp14(what, pixels=False)
        self.finish14(rnd)
        # What the blocks drew into the screen stays there; their art is compared by the briefing's own tests.
        a = o.r32(self.fs + 0x4ac)
        window = o.r32(a + 0xc)
        o.write(o.r32(window), bytes(max(s32(o.r32(a + 4)), 0) * max(s32(o.r32(a + 8)), 0)))
        p.probe_c14_wipe()

    def mp14(self, r, rnd, k):
        """Logistics::setUpMPPurchasing (MC1-284) on a purchase file with gifts, the purchase lists' stand-ins logging."""
        o, p, lg = self.o, self.probe, self.logistics
        what = f'round {rnd} network purchasing {k}'
        self.make_files(r, r.randrange(0, 5), False)
        (self.dir / 'mpp.fit').write_bytes(self.purchase_data(r, gifts=True).encode('latin-1'))
        p.probe_c14_reset()
        self.recs = []
        saved = [o.r32(lg + off) for off in (0x208, 0x20c, 0x210, 0x218)]
        for off in (0x208, 0x20c, 0x210, 0x218):  # (from no purchase lists: the round's own kept for its other calls)
            o.u32(lg + off, 0)
        self.real_mp = True
        try:
            o.call(MP_PURCHASING, ecx=lg, stack_args=(self.cstr('mpp'),))
        finally:
            self.real_mp = False
        p.probe_c14_mp(b'mpp')
        self.seen['mp'] += 1
        self.cmp14(what)
        # (the round's own lists back)
        for off, value in zip((0x208, 0x20c, 0x210, 0x218), saved):
            o.u32(lg + off, value)
        p.probe_c14_mp(None)

    def call14(self, r, rnd, k):
        o, p, lg = self.o, self.probe, self.logistics
        what = f'round {rnd} call {k}'
        results = r.random() < 0.3
        from_start = 1 if r.random() < 0.2 else 0
        keep = 1 if r.random() < 0.3 else 0
        solo = r.choice((0, 0, 1))
        planet = r.choice((0, 1))
        last = r.randrange(0, 5)
        number = r.randrange(0, 5)
        file_mission = r.randrange(0, 5)
        if from_start:
            results = False
        self.make_files(r, file_mission, results)
        for addr, which, value in ((SOLO, 1, solo), (CUR_PLANET, 0, planet), (LAST_STATE, 2, last)):
            o.u32(addr, value)
            p.probe_c14_set(which, value)
        # The number in the logistics object before the call: the file's overrides it unless the file names none.
        pre = r.choice((0, 1, 2, 3)) if results else r.choice((-1, 0, 1, 2, 3))
        o.u32(lg + 0xc, pre & 0xffffffff)
        p.probe_c14_set(3, pre)
        mission_name = b'xmaster'
        o.write(MISSION_NAME, mission_name + b'\0')
        p.probe_c14_str(3, mission_name)
        o.u32(tbs.RESOURCE, 77)
        p.probe_c14_set(10, 77)
        for off, which in ((0x208, 7), (0x20c, 8), (0x210, 9)):
            have = r.choice((0, 1))
            addr = o.alloc(16) if have else 0
            if addr:
                o.write(addr, bytes(16))
            o.u32(lg + off, addr)
            p.probe_c14_set(which, have)
        p.probe_c14_reset()
        self.recs = []
        p.probe_c14_str(4, NAME.encode())
        p.probe_c14_str(5, b'.pkk')
        want = s32(o.call(LOAD_CAMPAIGN, ecx=lg, stack_args=(self.cstr(NAME), self.cstr('.pkk'), from_start, keep)))
        got = p.probe_c14_call(from_start, keep)
        if want != got:
            self.fail(f'{what}: the original gave {want}, the port {got}')
        self.seen['calls'] += 1
        self.seen['planets'] += planet
        self.seen['fromstart'] += from_start
        self.seen['keeps'] += keep
        if o.r32(lg + 0x4) == 0:
            p.probe_c14_netgone()
        self.cmp14(what)


def brief_0401(probe):
    """The text of data\\missions\\brf0401.txt from the player's MISSION.FST, as the harness gave it: the codes (%fm, %fs, %fcN,
    %c, %tN) and the word FEDCOM taken out, %n a new line. It is what made the round-5 heap compare fail while the probe
    made the slide ports one at a time (MC1-436)."""
    from fastfiles import archives
    path = archives()['MISSION.FST']
    data = path.read_bytes()
    for off, packed, size, name in fst_entries(path):
        if name.lower() == 'data\\missions\\brf0401.txt':
            buf = ctypes.create_string_buffer(size + 16)
            n = probe.probe_lzdecomp(buf, data[off:off + packed], packed) if packed != size else None
            text = buf.raw[:n] if n is not None else data[off:off + size]
            return re.sub(rb'%(fm|fs|fc\d+|c|t\d+)', b'', text.replace(b'%n', b'\n')).replace(b'FEDCOM', b'')
    raise SystemExit('brf0401.txt is not in MISSION.FST')


def main():
    pinned = len(sys.argv) > 3 and sys.argv[3] == 'brf0401'
    rounds = int(sys.argv[1]) if len(sys.argv) > 1 else 10
    r = random.Random(int(sys.argv[2]) if len(sys.argv) > 2 else 241)
    t = Campaign()
    t.long_descriptions = not pinned  # (the pinned case is the old stream: round 5 is where the texts' free blocks tie)
    if pinned:
        t.pinned_brief = brief_0401(t.probe)
    Original.call.__defaults__ = (0, 0, (), 4_000_000_000)  # (the original's loadCampaign and loadQuickStart take more than 50 million instructions on the long descriptions: its readLine takes a line 254 bytes at a time and every description seek reads the file from the top)
    try:
        for rnd in range(rounds):
            if not t.make_round(r, rnd):
                continue
            t.mp_world(False, 0, 1, b'Alpha', r)
            t.misc(4, 500, tbs.RESOURCE)
            t.make_screen()
            t.build13(r)
            t.prime13(r)
            scen = t.string('scenario')
            o = t.o
            array = o.alloc(0x100)
            for i in range(16):
                o.u32(array + 4 * i, scen)
            o.u32(t.mission + 0x24, array)
            t.probe.probe_c14_scenarios(b'scenario', 16)
            t.probe.probe_c14_blocks()
            t.call14(r, rnd, 0)
            for k in range(3):
                t.quick14(r, rnd, k)
            for k in range(1, 6):
                t.call14(r, rnd, k)
            mr = random.Random(rnd * 7919 + 284)  # (its own stream: the other calls' rounds as before)
            for k in range(2):
                t.mp14(mr, rnd, k)
            t.chat_parent(False)
            t.drop14()
            t.finish14(rnd)
            t.o.call(tbs.DELETE, ecx=t.fs, stack_args=(1,))
            t.probe.probe_s12_free()
            t.o.u32(t.logistics + 0x4b4, t.saved_current)
            t.lobby_screens(False)
            t.compare_heap(t.lheap, 'logisticsHeap', f'round {rnd}: the screens freed')
    except Fail as e:
        finish(False, f'FAIL: {e}')
    s = t.seen
    finish(True, f'OK: loadCampaign, {s["calls"]} calls in {rounds} rounds ({s["results"]} with the previous mission\'s results, '
                 f'{s["fromstart"]} from the start, {s["keeps"]} keeping the pilots, {s["planets"]} on the second planet, '
                 f'{s["packets"]} packets, {s["quick"]} quick starts, {s["mp"]} network purchasings), against the original')


if __name__ == '__main__':
    main()
