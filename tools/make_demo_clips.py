#!/usr/bin/env python3
"""Renders the demo clips in docs/audio with build-tools/render_synth, then encodes them to small mp3 files.

Usage: python3 tools/make_demo_clips.py [clip-name ...]   (no names = all clips)
Needs: sh tools/build_synth_tools.sh first, and ffmpeg with libmp3lame.
Each clip plays a factory preset. Some clips turn knobs while playing (--ramp), so a pluck or a stab
opens up into a full Super Saw lead; the factory presets themselves are not changed.
"""
import json, os, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RENDER = os.path.join(ROOT, 'build-tools', 'render_synth')
OUT = os.path.join(ROOT, 'docs', 'audio')


class Clip:
    def __init__(self, bpm):
        self.s16 = 60.0 / bpm / 4.0
        self.ev = []

    def note(self, bar, slot, length, n, vel, gate=0.95):
        """slot and length in 16th notes; gate < 1 makes it staccato"""
        t = (bar * 16 + slot) * self.s16
        self.ev.append((n, round(t, 4), round(max(length, 0.5) * self.s16 * gate, 4), max(1, min(127, int(vel)))))

    def t(self, bar, slot=0):
        return round((bar * 16 + slot) * self.s16, 3)

    def notes(self):
        return ','.join(f'{n}@{t}+{l}:{v}' for n, t, l, v in self.ev)


# ---------- Hands Up Lead ----------
# What makes a hands up hook work (sources: Wikipedia "Hands up (music genre)", melodigging.com "hands up"):
#  - 140 to 145 BPM, major key, simple uplifting chords, supersaw lead, short staccato riffs, singable
#  - call and response, a big repeatable chorus
# Plus the usual melody rules (EDMProd, see the dance rhythm cheatsheet): one rhythm cell repeated every bar,
# chord tones on strong slots, a rising call and a falling answer, peak in bar 3, a pickup note into the next bar,
# the repeat changes only the ending, octave doubling for weight.
def hands_up():
    c = Clip(142)
    cell = [(0, 2), (2, 1), (3, 3), (6, 2), (8, 2), (10, 1), (11, 3), (14, 2)]   # x.xx..x.x.xx..x.  bouncy push on 3 and 11
    bars = [                                   # F  C  G  Am  F  C   (IV I V vi in C major)
        [69, 72, 77, 76, 72, 77, 81, 79],      # call: climbs to A5
        [79, 76, 72, 76, 79, 76, 74, 72],      # answer: falls back to C5
        [71, 74, 79, 81, 83, 81, 79, 81],      # call higher: peak B5 in bar 3
        [81, 79, 76, 72, 76, 74, 72, 71],      # answer, B4 pickup into the repeat
        [69, 72, 77, 76, 72, 77, 81, 79],      # call again
        [79, 76, 72, 76, 79, 81, 83, 84],      # new ending: runs up to C6
    ]
    for b, pitches in enumerate(bars):
        for i, ((slot, ln), n) in enumerate(zip(cell, pitches)):
            last = b == 5 and i == 7
            v = 120 if slot in (0, 3, 11) else 100
            if last:
                c.note(b, slot, 12, n, 124, 0.98); c.note(b, slot, 12, n - 12, 100, 0.98)
                continue
            c.note(b, slot, ln, n, v, 0.6); c.note(b, slot, ln, n - 12, v - 22, 0.6)
    return dict(preset='Hands Up Lead', bpm=142, notes=c.notes(), sets=[], ramps=[], len=11.0,
                description='Hands Up Lead: bouncy staccato hands up hook at 142 BPM over F C G Am, call and answer, octave doubled, ending on a run up to a held high C.')


# ---------- Trance Pluck that opens into a Super Saw lead ----------
def pluck_to_lead():
    c = Clip(138)
    prog = [57, 53, 48, 55, 57, 53]                # Am F C G Am F roots
    for b in range(3):                             # bars 1 to 3: 16th pluck arp
        r = prog[b]; third = 3 if b % 4 == 0 else 4
        pat = [r + 12, r + 12 + third, r + 19, r + 24, r + 19, r + 12 + third, r + 19, r + 24]
        for k in range(16):
            c.note(b, k, 1.6, pat[k % 8], 112 if k % 4 == 0 else 92)
        c.note(b, 0, 15, r - 12, 96)
    lead = [                                       # bars 4 to 6: the arp turns into a held lead line
        (3, [(0, 2, 74), (2, 2, 79), (4, 2, 83), (6, 2, 79), (8, 4, 81), (12, 4, 83)]),
        (4, [(0, 6, 84), (6, 2, 83), (8, 4, 81), (12, 2, 79), (14, 2, 76)]),
        (5, [(0, 6, 77), (6, 2, 79), (8, 8, 81)]),
    ]
    for b, notes in lead:
        c.note(b, 0, 15, prog[b] - 12, 96)
        for slot, ln, n in notes:
            c.note(b, slot, ln, n, 118); c.note(b, slot, ln, n - 12, 96)
    ramps = [  # knob moves from bar 2 to bar 4: filter opens, notes sustain, more detune
        f'fc=36:104:{c.t(1)}:{c.t(3, 8)}', f'fe=63:18:{c.t(1)}:{c.t(3, 8)}', f'fes=18:100:{c.t(1, 8)}:{c.t(3, 8)}',
        f'aes=12:112:{c.t(2)}:{c.t(3, 8)}', f'aed=82:110:{c.t(2)}:{c.t(3, 8)}', f'aer=45:64:{c.t(2)}:{c.t(3, 8)}',
        f'o1c1=76:96:{c.t(1)}:{c.t(3, 8)}',
    ]
    return dict(preset='Trance Pluck', bpm=138, notes=c.notes(), sets=['o1c2=112', 'fr=26', 'xl=55', 'dl=62'], ramps=ramps, len=11.5,
                description='Trance Pluck: 16th Super Saw pluck arp that opens up (filter, sustain, detune) into a full Super Saw lead melody, 138 BPM.')


# ---------- Uplift Stab that opens into a Super Saw lead ----------
def stab_to_lead():
    c = Clip(138)
    chords = [(69, 72, 76), (65, 69, 72), (67, 72, 76), (67, 71, 74)]
    cell = [(0, 2), (3, 2), (6, 2), (9, 2), (12, 1), (14, 2)]       # 3-3-3-3-2-2 stab rhythm
    for b in range(4):
        ch = chords[b]
        for i, (slot, ln) in enumerate(cell):
            v = 112 if slot in (0, 6, 12) else 96
            for n in ch: c.note(b, slot, ln, n, v)
            if b >= 2: c.note(b, slot, ln, ch[-1] + 12, v - 6)      # top voice joins: the lead is coming
    lead = [  # bars 5 and 6: held lead on top, chords under it
        (4, (69, 72, 76), [(0, 3, 88), (3, 3, 86), (6, 2, 84), (8, 4, 83), (12, 4, 84)]),
        (5, (65, 69, 72), [(0, 6, 89), (6, 2, 88), (8, 8, 84)]),
    ]
    for b, ch, notes in lead:
        for n in ch: c.note(b, 0, 16, n, 92)
        for slot, ln, n in notes:
            c.note(b, slot, ln, n, 120); c.note(b, slot, ln, n - 12, 100)
    ramps = [  # knobs open from bar 3 to bar 5
        f'fc=58:104:{c.t(2)}:{c.t(4)}', f'fe=54:16:{c.t(2)}:{c.t(4)}', f'fes=10:100:{c.t(2)}:{c.t(4)}',
        f'aes=20:112:{c.t(3)}:{c.t(4)}', f'aed=50:110:{c.t(3)}:{c.t(4)}', f'aer=28:60:{c.t(3)}:{c.t(4)}',
    ]
    return dict(preset='Uplift Stab', bpm=138, notes=c.notes(), sets=[], ramps=ramps, len=11.5,
                description='Uplift Stab: syncopated chord stabs that open up (filter, sustain) into a held Super Saw lead over the chords, 138 BPM.')


CLIPS = {'hands-up-lead': hands_up, 'trance-pluck-arp': pluck_to_lead, 'uplift-stab': stab_to_lead}


def render(name, spec, tmp):
    wav = os.path.join(tmp, name + '.wav')
    def run(vol):
        cmd = [RENDER, '--preset', spec['preset'], '--notes', spec['notes'], '--len', str(spec['len']), '--out', wav, '--set', f'vol={vol}']
        for s in spec['sets']: cmd += ['--set', s]
        for r in spec['ramps']: cmd += ['--ramp', r]
        line = subprocess.run(cmd, capture_output=True, text=True, check=True).stdout
        return float(line.split('peak ')[1].split(' ')[0])
    # The output stage limits above 0.8. Probe at a low volume (linear range), then pick the volume
    # that peaks at 0.7, so the clip is never squashed by the limiter.
    probe = 12
    peak = run(probe)
    vol = max(1, min(127, int(probe * 0.7 / max(peak, 1e-3))))
    peak = run(vol)
    mp3 = os.path.join(OUT, name + '.mp3')
    fade = spec['len'] - 1.5
    det = subprocess.run(['ffmpeg', '-i', wav, '-af', 'volumedetect', '-f', 'null', '-'], capture_output=True, text=True).stderr
    gain = -3.0 - float(det.split('max_volume: ')[1].split(' ')[0])     # peak at -3 dBFS, same as the other clips
    subprocess.run(['ffmpeg', '-y', '-loglevel', 'error', '-i', wav, '-af', f'volume={gain:.2f}dB,afade=t=out:st={fade}:d=1.5',
                    '-t', str(spec['len']), '-ac', '2', '-c:a', 'libmp3lame', '-b:a', '96k', mp3], check=True)
    print(f'{name}: vol {vol}, peak before limiter {peak:.2f} -> {mp3}')


def main():
    names = sys.argv[1:] or list(CLIPS)
    meta_path = os.path.join(OUT, 'clips.json')
    meta = json.load(open(meta_path))
    by = {m['file']: m for m in meta}
    with tempfile.TemporaryDirectory() as tmp:
        for name in names:
            spec = CLIPS[name]()
            render(name, spec, tmp)
            by[name + '.mp3'] = {'file': name + '.mp3', 'preset': spec['preset'], 'description': spec['description']}
    json.dump([by[m['file']] for m in meta], open(meta_path, 'w'), indent=2)


if __name__ == '__main__':
    main()
