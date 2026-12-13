#!/usr/bin/env python3
"""Fever Dream on an FM-1, round 2: adds the boards for the owner's first test on a real FM-1 (12 December 2026) to
the Design canvas. Round 1's boards stay where the owner left them; round 2 goes under them.

  python3 gen_fm1_v2.py            (the pictures; upload them, their /_blob urls into canvas/assets-v2.json)
  python3 gen_canvas_v2.py LIVE.json   (LIVE.json: the canvas.json as it is live now)

Writes canvas/project/R2-*.dc.html and canvas/project/canvas.json (the live one plus round 2). Standard library only.
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gen_canvas as g1  # noqa: E402  (its page(), section(), k() and colours)

page, section, k, h2, col, esc, write = g1.page, g1.section, g1.k, g1.h2, g1.col, g1.esc, g1.write
INK, DIM, ACC, RULE = g1.INK, g1.DIM, g1.ACC, g1.RULE
PROJ = g1.PROJ
A2 = json.load(open(os.path.join(HERE, 'canvas', 'assets-v2.json')))
GREEN, YELLOW, CYAN = '#4bd26b', '#f2d22e', '#2cc6d2'
Y0 = 4080


def screen_board(slug, title, opened, controls, says, lights):
    img = A2[slug]
    left = (f'<figure style="margin: 0; display: flex; flex-direction: column; gap: 10px; flex: none">'
            f'<img class="px" src="{img}" width="480" height="480" alt="{esc(title)} on the FM-1 screen, drawn at 2x: {esc(says)}" '
            f'style="display: block; width: 480px; height: 480px; outline: 2px solid {RULE}">'
            f'<figcaption style="color: {DIM}; font-size: 12px">240 x 240 LCD shown at 2x</figcaption></figure>')
    right = (f'<div style="display: flex; flex-direction: column; gap: 14px; min-width: 0; flex: 1">'
             f'<p style="margin: 0; font-family: Silkscreen, monospace; font-size: 13px; color: {GREEN}">ROUND 2</p>'
             f'<h1 style="margin: 0; font-family: Silkscreen, monospace; font-weight: 400; font-size: 28px; color: {INK}">{esc(title)}</h1>'
             f'<p style="margin: 0; color: {DIM}">{opened}</p>'
             f'{section("The controls here", controls)}'
             f'<section>{h2("Says", "#6FC3DF")}<p style="margin: 0">&#8220;{esc(says)}&#8221;</p></section>'
             f'<section>{h2("Lights", YELLOW)}<p style="margin: 0; color: {DIM}">{esc(lights)}</p></section>'
             f'</div>')
    return page(title, 1120, 720, left + right)


# --- the panel, drawn with its new jobs -------------------------------------------------------------------------------
def keybed():
    """The FM-1's keybed: 11 black keys over 16 white ones (F3..G5), each with its job in round 2."""
    whites = ['W1', 'W2', 'W3', 'W4', 'W5', 'W6', 'W7', 'W8', 'W9', 'W10', 'W11', 'W12', 'W13', 'W14', 'W15', 'W16']
    over = [0, 1, 2, 4, 5, 7, 8, 9, 11, 12, 14]          # the white key each black key sits after
    wk = 44
    out = [f'<div style="position: relative; width: {16 * wk}px; height: 150px; flex: none">']
    for i, w in enumerate(whites):
        out.append(f'<div style="position: absolute; left: {i * wk}px; top: 0; width: {wk - 3}px; height: 150px; '
                   f'background: {INK}; border-radius: 0 0 5px 5px; color: #0f1219; font: 11px Silkscreen, monospace; '
                   f'display: flex; align-items: flex-end; justify-content: center; padding-bottom: 6px; box-sizing: border-box">{w}</div>')
    for j, wi in enumerate(over):
        b = 'B%d' % (j + 1)
        hue = YELLOW if j == 10 else ACC
        job = 'SHIFT 2' if j == 10 else 'DEV %d' % (j + 1)
        out.append(f'<div style="position: absolute; left: {wi * wk + wk - 16}px; top: 0; width: 28px; height: 88px; '
                   f'background: #2c3242; border: 2px solid {hue}; border-radius: 0 0 4px 4px; color: {hue}; '
                   f'font: 9px Silkscreen, monospace; display: flex; flex-direction: column; align-items: center; '
                   f'justify-content: flex-end; padding-bottom: 4px; box-sizing: border-box; text-align: center">'
                   f'<span>{b}</span><span style="color: {INK}; font-size: 7px">{job}</span></div>')
    out.append('</div>')
    return ''.join(out)


MAP = col(
    '<p style="margin: 0; font-family: Silkscreen, monospace; font-size: 13px; color: #4bd26b">ROUND 2 &middot; 12 DECEMBER 2026</p>'
    '<h1 style="margin: 0; font-family: Silkscreen, monospace; font-weight: 400; font-size: 34px; line-height: 1.2">'
    'After the first test on a real FM-1</h1>'
    f'<p style="margin: 0; color: {DIM}; max-width: 700px">It linked over Wi-Fi and played. These boards replace round 1\'s '
    'map (the overview\'s "The map, on every view" and the SHIFT board). The look, the views and decisions 1-10 stay. '
    'The shortcuts now follow the owner\'s own FM-1 firmwares: Fizz, Elasticat and Evil Genius.</p>',
    keybed(),
    section('Settled by the owner (answers of 12 December)', [
        f'{k("PRESETS")} picks the track. {k("SELECT")} still walks the chain, {k("ALGORITHM")} turns the page of four knobs: that part worked.',
        f'{k("Black keys")} pick the device in the chain. A device\'s key again: its next page, round (Fizz\'s groups).',
        f'{k("B11 click")} flips the white keys between steps and an in-scale keyboard, in every view; {k("K1-K4")} keep editing (Fizz).',
        f'{k("GLO")} is SHIFT. {k("OCT- / OCT+")} are F1 / F2: a quick tap is the octave (Fizz); held they are modifiers; SHIFT + F1 / F2 undo / redo.',
        f'{k("F1 held + white keys")} copy, then paste steps; {k("F2 held + white keys")} pick steps up, then drop them.',
        f'On a {k("drum track")} the black keys stay devices; {k("B11 held")} makes the 16 white keys pick the pad.',
        f'{k("SEL")}: the track\'s layout (CHROMATIC, DRUM 16, CHORAL ROOT ...), kept per track; click toggles, hold picks.',
        f'No step selection: hold a step to edit it (Elektron, the Move). Mute and solo in MIX only.',
        f'{k("Contrast")}: the page\'s colours, darks darker and lights lighter.',
        f'{k("Page feedback")}: as Fizz: the page dots first in the panel\'s top line, then the page\'s name; a page change said big for a moment.',
    ], GREEN),
)

MAP2 = col(
    section('Fixed since the test (on the Move now)', [
        'Scale names: the KEYS view says MINOR, DORIAN ..., not a number; speech says "Key: C minor".',
        'The key lights go out as they change, every 10 ms, not with the screen\'s frames.',
        'Two screen frames in flight when the FM-1 takes two: one decodes while the next travels.',
        'Measured on the owner\'s Wi-Fi: a frame acknowledged in 75-140 ms (signal -70 dBm). Sound never waits for the screen.',
    ], CYAN),
    section('The FM-1\'s key lights', [
        'One colour, four levels: they cannot show a device\'s colour. On the black keys: the chosen device lit, a device there dim, no device off.',
        'The screen carries the colours: the chain at the foot, each box marked with its key (B1 ...) and its kind\'s colour.',
        'B11: lit while held, dim while the keyboard is on (the flip), faint otherwise (Fizz\'s B11 light).',
    ], CYAN),
    w=620,
)

# --- the open gaps, each with a proposal --------------------------------------------------------------------------------
def q(n, title, prop, alt):
    return (f'<li style="margin: 0 0 10px">{k("%d. %s" % (n, title))}<br>'
            f'<span style="color: {GREEN}">Proposed:</span> {prop}<br>'
            f'<span style="color: {DIM}">Or: {alt}</span></li>')


DECISIONS = [
    ('Mute and solo', 'only in MIX, where B1-B8 are the tracks: tap selects, double tap solos, hold mutes.'),
    ('MIX and SESSION', 'the black keys are the tracks there: MIX selects (and mutes, solos); SESSION: B + a white key launches a clip.'),
    ('Copy and delete a device', 'F1 + a black key copies that device, F1 + another black key puts the copy there; F2 + a black key deletes it (pressed twice).'),
    ('Ten devices on keys', 'B1-B10 show ten devices in chain order; SELECT reaches the rest, and the black keys scroll so the chosen one is always among them (on device 12 they show 3-12).'),
    ('No step selection', 'none on the FM-1, Elektron style as on the Move: hold a step to edit it. (It confused Fizz, Evil Genius and Elasticat players.) B11 held + white keys picks the pad on a kit and does nothing else.'),
    ('F3', 'OCT- and OCT+ together: panic, all notes off.'),
    ('Shift + knobs', 'Shift + ALGORITHM scale, Shift + PRESETS root (Fizz), Shift + SELECT tempo.'),
    ('Moving a device', 'as Fizz moves a MIDI effect: hold its black key and turn SELECT.'),
    ('SEL is the layout key', 'a layout belongs to its track and is remembered with it. SEL clicked toggles between the default (black keys devices, white keys notes or steps) and the track\'s chosen layout; SEL held picks it: CHROMATIC (27 keys), DRUM 16 (16 pitches, on a kit), CHORAL ROOT (when the track has it), more later. SEL\'s light: off no layout, dim available, lit on. In a layout OCT- / OCT+ are its octave; K1-K4 still edit the chosen device; PRESETS still switches tracks.'),
    ('FX', 'keeps the buses (round 1).'),
    ('Contrast', 'build the curve with its two numbers easy to change; tune on the FM-1.'),
    ('The step view', 'B11, F1 and F2 held show the clip\'s pages as a 4 x 2 grid of step boxes and the page\'s steps (trigs, locks, ghosts, the playing step); B11 + B1-B8 change the page, as Fizz (13 December).'),
]
QUESTIONS = col(
    '<p style="margin: 0; font-family: Silkscreen, monospace; font-size: 13px; color: #4bd26b">ROUND 2</p>'
    '<h1 style="margin: 0; font-family: Silkscreen, monospace; font-weight: 400; font-size: 30px">Decisions, 13 December</h1>'
    f'<p style="margin: 0; color: {DIM}">What the new map left open, answered by the owner.</p>',
    '<ul style="margin: 0; padding-left: 18px">' + ''.join(f'<li style="margin: 0 0 8px">{k(t + ":")} {d}</li>' for t, d in DECISIONS) + '</ul>',
)

CONTRAST = col(
    '<p style="margin: 0; font-family: Silkscreen, monospace; font-size: 13px; color: #4bd26b">ROUND 2</p>'
    '<h1 style="margin: 0; font-family: Silkscreen, monospace; font-weight: 400; font-size: 30px">Contrast: now, and more</h1>'
    f'<p style="margin: 0; color: {DIM}; max-width: 900px">The build\'s own FM-1 screens (left of each pair) and the same with the curve '
    '(right): the page\'s colours kept, darks under 20 of 255 black, lights over 232 white, straight between. Applied as the '
    'FM-1\'s screen is filled, so the page and the Move are unchanged. A screen hides its own levels: judge on the FM-1.</p>',
    '<div style="display: flex; gap: 24px; flex-wrap: wrap">' + ''.join(
        f'<figure style="margin: 0; display: flex; flex-direction: column; gap: 6px">'
        f'<div style="display: flex; gap: 8px">'
        f'<img class="px" src="{A2[n + "-now"]}" width="240" height="240" alt="{n} now" style="outline: 2px solid {RULE}">'
        f'<img class="px" src="{A2[n + "-more"]}" width="240" height="240" alt="{n} with more contrast" style="outline: 2px solid {RULE}">'
        f'</div><figcaption style="color: {DIM}; font-size: 12px">{n[3:].upper()}: now / more contrast</figcaption></figure>'
        for n in ('01-track', '06-mix', '08-keys')) + '</div>',
)

SCREENS = [
    ('A-track-device-keys', 'TRACK: devices on the black keys', f'{k("HOME")}. As round 1, but the chain at the foot is the black keys.', [
        f'{k("B1-B10")}: ten of the chain\'s devices in order, scrolling with SELECT so the chosen one is among them; each box carries its key\'s number and a line of its kind\'s colour (MIDI effect yellow, instrument orange, audio effect cyan).',
        f'{k("PRESETS")}: the track (the block top left and the name change; "Track 4, Lead").',
        f'{k("SELECT")} walks the chain too; {k("ALGORITHM")} the pages. A black key held + {k("SELECT")}: move that device.',
        f'The panel\'s top line, Fizz\'s way: the page dots first (always there), then the page\'s name, the device\'s name right.',
    ], 'Track 3, Brass Pad. June, VCF, page 1 of 4.', 'B1-B4 dim (devices there), B2 lit (chosen), B5-B10 off.'),
    ('I-page-turned', 'A page turned', f'{k("B2")} again (the chosen device\'s key) or {k("ALGORITHM")}.', [
        'The device\'s key again: its next page, round to the first after the last (Fizz\'s group keys).',
        'The dots move at once; the page\'s name follows them; the knobs\' labels are the new page\'s.',
        'For 1 s the well says it big: PAGE 2  ENV, over the new page\'s picture. A turn of a knob ends it early.',
        'Speech: "Page 2 of 4, Envelope." Then each turn as before.',
    ], 'Page 2 of 4, Envelope.', 'B2 blinks once on the turn.'),
    ('B-track-keyboard', 'Play and edit: B11 clicked', f'A quick click of {k("B11")}, in any view (Fizz).', [
        'The white keys play the track\'s scale from the octave\'s root (W1 the root); the knobs go on editing the device.',
        f'The top bar\'s green KEYS mark says the keys play; the notes held show in the well, green.',
        f'Black keys stay the devices; {k("OCT- / OCT+")} tapped move the octave. A step held still edits that step (no step selection).',
        f'{k("B11")} clicked again: the white keys are the steps again. The switch is one for every view.',
    ], 'Keyboard on. C minor, octave 3.', 'White keys: in-scale dim, roots mid, held lit. B11 dim while on.'),
    ('C-drum-b11-pads', 'A drum track: B11 held', f'Hold {k("B11")} on a track with a kit.', [
        'The pages grid, the sixteen pads over the white keys (the chosen one white), and the chosen pad\'s step row at the foot. No help words: the pad\'s name is in the top bar.',
        f'{k("B1-B8")}: the page, as on any track. A white key picks that pad (silent: Shift + pad is silent on the Move too); the steps above change to its steps.',
        'Let go: the black keys are the chosen pad\'s devices (its sampler, its effects), K1-K4 its knobs.',
    ], 'B11. Pad 2, Snare, page 2 of 4.', 'B1-B4 the clip\'s pages (page 2 lit); white keys: pads with a sound dim, the chosen one lit.'),
    ('D-b11-map', 'B11 held: the step view and the pages', f'Hold {k("B11")} 300 ms.', [
        'The step view (the owner, 13 December): the clip\'s pages as a 4 x 2 grid of square boxes (pages 1-4 over 5-8, as B1-B8), each box its page\'s 16 steps as dots, so a page never reads as a track; the page shown edged white, the playing page with a bar under it, a page past the clip\'s length an empty dark square. At the foot of the screen, next to the keys, the shown page\'s 16 steps, one over each white key: a trig a block, a trig with locks dimmer with a white cap, a ghost step the same block dithered (see-through), no step only a line at the foot; no outlines, the playing step drawn white.',
        f'{k("B1-B8")} change the page, as Fizz (tap: show and edit that page). The page number also stays in the top bar.',
        f'Click: the white keys play or are steps. A step held, then {k("B11")}: reset that step. {k("PRESETS")}: the clip.',
        'No step selection: hold a step to edit it.',
    ], 'B11. Page 2 of 4, playing page 1. Trigs on 1, 7, 9, 12, 15; locks on 5 and 13; ghosts on 3 and 11.', 'B1-B4 the clip\'s pages: page 2 lit, the others dim, the playing page blinking.'),
    ('E-f1-map', 'F1 (OCT-) held: copy', f'Hold {k("OCT-")} 300 ms.', [
        'The same pages grid and step row (as B11), so what is copied is seen: copied steps with a yellow bar over them; the count in the top bar.',
        'Held + white keys: copy, then paste (Fizz, Elasticat). Held + a black key: copy that device, then another black key: put it there.',
        f'Tap: octave down. {k("OCT+")} too: F3, panic. {k("SHIFT")} + {k("F1")}: undo.',
    ], 'F1, copy. Page 2 of 4. Steps 5 to 8 copied.', 'Copied steps\' keys blink; every key with an F1 job lit.'),
    ('F-f2-map', 'F2 (OCT+) held: move', f'Hold {k("OCT+")} 300 ms.', [
        'The same pages grid and step row; steps in the hand with a yellow bar over them; the count in the top bar.',
        'Held + white keys: pick steps up, then drop them (Fizz\'s move; the hand is kept across a page change). Held + a black key: delete that device, pressed twice.',
        f'Tap: octave up. {k("SHIFT")} + {k("F2")}: redo.',
    ], 'F2, move. Page 2 of 4. Steps 9 and 12 in the hand.', 'Steps in the hand blink; every key with an F2 job lit.'),
    ('G-shift-map', 'SHIFT (GLO) held: the map', f'Hold {k("GLO")} 300 ms.', [
        f'{k("F1 / F2")} undo / redo; {k("SAVE")} save the project; {k("HOME")} settings; {k("SELECT")} tempo.',
        f'{k("ALGORITHM")} scale, {k("PRESETS")} root (Fizz); a knob: fine steps (Fizz and Elasticat).',
        f'A white key: ghost step; {k("REC")}: capture.',
    ], 'Shift. F1, F2: undo, redo. Select: tempo.', 'Every control with a Shift job lit.'),
    ('J-sel-layouts', 'SEL held: the track\'s layout', f'Hold {k("SEL")} 300 ms.', [
        'The layouts this track can have; one not possible here is dark (DRUM 16 needs a kit). The track\'s choice is kept with it.',
        f'{k("SELECT")} picks; let go of {k("SEL")} and it is chosen. A {k("SEL")} click then turns it on or off.',
        'Track 1 in CHORAL ROOT, PRESETS to track 2 (its drums, the default keys), PRESETS back: CHORAL ROOT again.',
        f'{k("SEL")} light: off no layout chosen, dim chosen but off, lit on.',
    ], 'Layout for track 3: Choral Root.', 'SEL lit while held.'),
    ('H-keys-choralroot', 'The CHORAL ROOT layout', f'{k("SEL")} clicked on a track whose chosen layout is CHORAL ROOT.', [
        'The keybed is ChoralRoot FM-1\'s: F#3 / G#3 / A#3 held are DIM / MIN / MAJ (G#3 + A#3: SUS); F3-B3 the extensions 6, m7, M7, 9; C4-G5 the roots.',
        'The well: the chord\'s name big, its notes under; the key top right ("KEY C"), as ChoralRoot\'s screen.',
        f'{k("OCT- / OCT+")} move the roots an octave; both: panic. {k("SEL")} again: the default keys.',
        'The notes go into the track\'s chain through ChoralRoot as on the page: one sound path.',
    ], 'Choral Root, key of C. C minor 7: C, E flat, G, B flat.', 'Type keys lit while held, extension keys dim, roots of the key dim, the root playing lit.'),
]


def main():
    live = json.load(open(sys.argv[1]))
    boards, order = live['boards'], live['order']

    def add(name, html, x, y, w, h, title):
        write(os.path.join(PROJ, name), html)
        boards[name] = {'x': x, 'y': y, 'w': w, 'h': h, 'title': title}
        if name not in order:
            order.append(name)

    add('R2-Map.dc.html', page('Round 2: the new map', 1720, 1080, MAP + MAP2), 0, Y0, 1720, 1080, 'Round 2: the new map')
    add('R2-Questions.dc.html', page('Round 2: decisions', 1120, 1080, QUESTIONS), 1800, Y0, 1120, 1080, 'Round 2: decisions')
    for i, (slug, title, opened, controls, says, lights) in enumerate(SCREENS):
        add('R2-%s.dc.html' % slug, screen_board(slug, title, opened, controls, says, lights),
            (i % 3) * 1200, Y0 + 1240 + (i // 3) * 800, 1120, 720, title)
    add('R2-Contrast.dc.html', page('Contrast', 1720, 560, CONTRAST), 0, Y0 + 1240 + 4 * 800, 1720, 560, 'Contrast: now, and more')
    live['notes']['round2'] = {'x': 0, 'y': Y0 - 120, 'text': 'Round 2: after the first test on a real FM-1 (12 December 2026)',
                               'kind': 'title1', 'maxW': 3520}
    write(os.path.join(PROJ, 'canvas.json'), json.dumps(live, indent=1))
    print('round 2:', len([o for o in order if o.startswith('R2-')]), 'boards')


if __name__ == '__main__':
    main()
