#!/usr/bin/env python3
"""Fever Dream on an FM-1: writes the Design canvas's files (canvas/project/*) from the screens and the notes below.

The pictures are uploaded to the canvas first (their /_blob urls are in canvas/assets.json); run gen_fm1_screens.py
before this. Standard library only.
"""
import html
import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
PROJ = os.path.join(HERE, 'canvas', 'project')
ASSETS = json.load(open(os.path.join(HERE, 'canvas', 'assets.json')))

INK, DIM, ACC, GROUND, PANEL, RULE = '#eae6d4', '#9aa1b5', '#f07a28', '#0f1219', '#1a1e2a', '#3a4256'  # the page's colours
FONTS = ('<link rel="preconnect" href="https://fonts.googleapis.com">\n'
         '<link href="https://fonts.googleapis.com/css2?family=Silkscreen&amp;family=Inter:wght@400;600&amp;display=swap" '
         'rel="stylesheet">')


def esc(s):
    return html.escape(s, quote=True)


def page(title, w, h, body):
    return f'''<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<title>{esc(title)}</title>
<script src="./support.js"></script>
</head>
<body>
<x-dc>
<helmet>
{FONTS}
<style>
body{{margin:0}}
a{{color:{ACC}}}a:hover{{color:#FFB08A}}
img.px{{image-rendering:pixelated;image-rendering:crisp-edges}}
</style>
</helmet>
<div style="width: {w}px; min-height: {h}px; box-sizing: border-box; background: {GROUND}; color: {INK}; font-family: Inter, system-ui, sans-serif; font-size: 14px; line-height: 1.45; padding: 40px; display: flex; gap: 40px">
{body}
</div>
</x-dc>
<script type="text/x-dc" data-dc-script data-props='{{"$preview":{{"width":{w},"height":{h}}}}}'>
class Component extends DCLogic {{
renderVals() {{
return {{}};
}}
}}
</script>
</body>
</html>
'''


def h2(t, c=ACC):
    return f'<h2 style="margin: 0 0 8px; font-family: Silkscreen, monospace; font-weight: 400; font-size: 18px; letter-spacing: 0.5px; color: {c}">{esc(t)}</h2>'


def ul(items):
    lis = ''.join(f'<li style="margin: 0 0 4px">{i}</li>' for i in items)
    return f'<ul style="margin: 0; padding-left: 18px">{lis}</ul>'


def k(t):  # a control's name
    return f'<b style="color: {INK}; font-weight: 600">{esc(t)}</b>'


def section(title, items, c=ACC):
    return f'<section style="display: flex; flex-direction: column">{h2(title, c)}{ul(items)}</section>'


# --- the screens ---------------------------------------------------------------------------------------------------
SCREENS = [
    ('01-track-device', 'TRACK: a device', f'{k("HOME")}. The track\'s chain, its device under SELECT, four knobs.', [
        f'{k("SELECT")} walks the chain in signal order (the belt at the foot); the header names device and page.',
        f'{k("ALGORITHM")} turns the FM-1\'s pages of four knobs, set per device (decision 6); the marks top right show which.',
        f'{k("K1-K4")}: the four values. Each is the page\'s knob: a cap and an arc in the panel\'s colour, the label above, the value under.',
        f'{k("W1-W16")}: the clip\'s steps (click: on / off; hold 300 ms: the held step). {k("PRESETS")}: the step page.',
        f'{k("F2")} adds a device after this one (opens BROWSE). {k("SHIFT")} + {k("SELECT")} moves it.',
    ], 'Track 3, Bass, June. Filter, page 1 of 4, knobs 1 to 4. Cutoff: 1.24 kilohertz. (A turn says only "Cutoff: 1.31 kilohertz".)',
        'Step keys: trigs lit, trigs with locks dimmer (decision 8), the playing step bright. B3 lit (the track), B1-B8 dim where a track has a clip.'),
    ('02-track-step-held', 'TRACK: a step held', f'Hold a white key 300 ms in {k("TRACK")} or {k("STEPS")}.', [
        'The top bar turns green and says it: STEP 5 HELD, and how many steps are held (the page\'s step card bar).',
        f'{k("K1-K4")} lock values onto the held step: a white diamond by the label, the arc white (the page\'s lock sign).',
        'The well\'s picture and readout follow the held step\'s values.',
        f'Several keys held together are one selection. {k("B10")} (Delete) + a step clears it; one Undo brings it back.',
        'Let go: the track\'s values again. Nothing shows before 300 ms; a click only toggles the step.',
    ], 'Step 5 held. Cutoff locked: 2.8 kilohertz.',
        'The held key lit; other trigs as on TRACK: plain trigs lit, trigs with locks dimmer.'),
    ('03-steps', 'STEPS: the clip', f'{k("SEQ")}. The page as a piano roll with the steps under it.', [
        'The page\'s SEQ > STEP: a column a step, the row chosen by the tabs (VEL here), white is the playing step, the held one outlined.',
        f'{k("ALGORITHM")} is the step cursor: one step selected without holding (full left: none), as Elasticat\'s ALGO.',
        f'{k("PRESETS")}: the page (1-16, 17-32 ...). Pages and length: Fever Dream\'s rules (DESIGN.md 7.4).',
        f'With a step held or selected: {k("K1")} note, {k("K2")} velocity, {k("K3")} length, {k("K4")} chance. {k("SELECT")} turns to the TRIG page (micro, ratchet, condition).',
        f'With none: {k("K1-K4")} are the clip\'s speed, length, swing and groove.',
    ], 'Track 3, clip 2, steps 1 to 16. Step 7 held: A sharp 2, velocity 100, length 2 steps, chance 75%.',
        'Steps as on TRACK; the held step lit.'),
    ('04-keys', 'KEYS: play the track', f'{k("HOME")} again (HOME, HOME: TRACK, KEYS).', [
        'All 27 keys play the selected track, with velocity and pressure (RemoteFM1\'s TOUCH).',
        f'{k("OCT-")} / {k("OCT+")} move the octave here, as printed (elsewhere they are F1 back / F2 OK).',
        f'{k("K1")} octave, {k("K2")} scale, {k("K3")} root, {k("K4")} velocity (fixed or touch).',
        'The notes held are named top right (Elasticat\'s KEYBOARD does this in its header). Keys out of the scale are dark.',
        f'{k("B1-B8")} are notes here, so the track is chosen before (TRACK, MIX or SESSION).',
    ], 'Keys, track 3, C minor, in key, octave 3. (Notes are not named while playing; on request.)',
        'Key LEDs: in-scale keys dim, roots mid, held keys lit.'),
    ('05-mix', 'MIX', f'{k("EDIT")}. The eight tracks, one strip each (at most eight on this screen). Returns and master: {k("FX")}.', [
        f'{k("B1-B8")} select a track (also {k("SELECT")}); its number block is outlined in white.',
        f'{k("K1")} level, {k("K2")} pan, {k("K3")} send 1, {k("K4")} send 2; {k("ALGORITHM")} turns to send 3.',
        f'{k("B11")} (Mute) + a track key: mute. {k("SHIFT")} + {k("B11")} + a track key: solo.',
        f'{k("MASTER")} is the master level, everywhere.',
        'The meters move with the sound; a muted track is dim.',
    ], 'Mix. Track 3: level minus 3 decibels, pan centre, send 1 20%, send 2 0%. Track 5 muted.',
        'B1-B8: lit selected, dim others, off muted. White keys: the steps, as everywhere.'),
    ('06-session', 'SESSION: clips and scenes', f'{k("SEQ")} again (SEQ, SEQ: STEPS, SESSION).', [
        'Columns are tracks, rows are scenes, as Fever Dream\'s Session (DESIGN.md 8.1); four scenes shown.',
        f'{k("W1-W16")} launch scenes 1-16. Hold a track key {k("B1-B8")} + a white key: that track\'s clip in that scene.',
        f'{k("SHIFT")} + a track key: stop that track at the launch quantize.',
        f'{k("SELECT")} or {k("PRESETS")} scroll the scenes shown. {k("K1-K4")} have no job here: dark and dead.',
        'A clip is a block of its track\'s colour, dim; playing: full colour with a white play mark; queued: white edge; empty: a dark block.',
    ], 'Session, scenes 1 to 4. Track 3 selected. Scene 1, Verse. Track 1 clip 1 playing, track 2 clip 2 queued, track 6 clip 2 stopping. Launch at 1 bar.',
        'White keys: scenes with clips dim, the playing scene lit, a queued one blinking.'),
    ('07-browse', 'BROWSE: add or swap', f'{k("SAVE")} (printed SAVE; Elasticat calls it FILE). {k("SHIFT")} + {k("SAVE")} saves the project.', [
        'The page\'s browser, in its cyan: list tabs on top, the chosen row a cyan block. (The list workflow is Elasticat\'s.)',
        f'{k("SELECT")} moves; {k("PRESETS")} picks the list: synths, samplers, kits, MIDI effects, audio effects, my presets.',
        'Sorted by name, as Fever Dream\'s browser. The box shows back / OK.',
        f'{k("F2")}: add or load; {k("F1")}: back. Hold a white key: preview through the engine.',
        'The same lists as the page\'s browser; nothing is only here.',
    ], 'Add to track 3: Synths, 6. June, poly synth. (Each turn says the name it lands on.)',
        'F1 and F2 lit; other mode buttons dim.'),
    ('08-transport', 'TRANSPORT and status', f'{k("ARP")}. Tempo, position, record, the link.', [
        f'{k("PLAY")}: play / stop everywhere (its green LED while playing). {k("REC")}: record.',
        f'{k("K1")} tempo, {k("K2")} swing, {k("K3")} click, {k("K4")} record quantize.',
        'PLAY, REC and CLICK are the page\'s buttons: a block of colour when on.',
        'The Wi-Fi bars are the FM-1\'s own signal (RemoteFM1\'s WIFI GET).',
        'The tempo in a well at 3x the face: the one number that matters here.',
    ], 'Playing, 120 beats a minute, bar 12, beat 3. Recording. Click off. FM-1 on Wi-Fi, signal good.',
        'PLAY green while playing, REC lit while recording.'),
    ('09-shift-map', 'SHIFT held: the map', f'{k("GLO")} held 300 ms (GLO is SHIFT, as in Elasticat).', [
        'Fever Dream\'s rule: a held modifier shows what it does. The list is what SHIFT + each control does.',
        f'Copy ({k("B9")}), Delete ({k("B10")}) and Mute ({k("B11")}) show their own maps the same way.',
        'Let go: gone. A quick press shows nothing.',
        'The top bar is yellow: a modifier, not a view. Each key is the page\'s off button with its yellow label.',
    ], 'Shift. Save: save project. Home: settings. Play: retrigger clips. Rec: capture. F1: undo. F2: redo. B11 and a track key: solo. Select: move device. A white key: ghost step.',
        'Every control with a Shift job lit; the rest dark.'),
]


def screen_board(slug, title, opened, controls, says, lights):
    img = ASSETS[slug]
    left = (f'<figure style="margin: 0; display: flex; flex-direction: column; gap: 10px; flex: none">'
            f'<img class="px" src="{img}" width="480" height="480" alt="{esc(title)} on the FM-1 screen, drawn at 2x: {esc(says)}" '
            f'style="display: block; width: 480px; height: 480px; outline: 2px solid {RULE}">'
            f'<figcaption style="color: {DIM}; font-size: 12px">240 x 240 LCD shown at 2x: 120 x 120 of the page\'s dots, each dot 4 x 4 here</figcaption></figure>')
    right = (f'<div style="display: flex; flex-direction: column; gap: 14px; min-width: 0; flex: 1">'
             f'<h1 style="margin: 0; font-family: Silkscreen, monospace; font-weight: 400; font-size: 28px; color: {INK}">{esc(title)}</h1>'
             f'<p style="margin: 0; color: {DIM}">{opened}</p>'
             f'{section("The controls here", controls)}'
             f'<section>{h2("Says", "#6FC3DF")}<p style="margin: 0">&#8220;{esc(says)}&#8221;</p></section>'
             f'<section>{h2("Lights", "#FFD23F")}<p style="margin: 0; color: {DIM}">{esc(lights)}</p></section>'
             f'</div>')
    return page(title, 1120, 720, left + right)


# --- the overview ----------------------------------------------------------------------------------------------------
def col(*parts, w=None):
    st = f'width: {w}px; flex: none' if w else 'flex: 1; min-width: 0'
    return f'<div style="{st}; display: flex; flex-direction: column; gap: 22px">{"".join(parts)}</div>'


OVERVIEW = col(
    f'<h1 style="margin: 0; font-family: Silkscreen, monospace; font-weight: 400; font-size: 34px; line-height: 1.2">'
    f'Fever Dream, played from an FM-1</h1>'
    f'<p style="margin: 0; color: {DIM}; max-width: 460px">An optional control surface. An FM-1 running RemoteFM1\'s Wi-Fi build '
    'sends its keys, buttons and knobs to Fever Dream, and Fever Dream draws its own views on the FM-1\'s 240 x 240 screen. '
    'Fever Dream runs no FM-1 firmware: the FM-1 is only a panel.</p>',
    section('How it connects', [
        'Once, over a USB cable: the FM-1 joins the 2.4 GHz network (RemoteFM1\'s WIFI SET; RemoteFM14Move\'s Wi-Fi page already does this).',
        f'Fever Dream broadcasts {k("RFM1?")} to UDP 7741 every 2 s, and asks the address it last linked first.',
        'It connects to TCP 7740: HELLO, SESSION (keepalive 10 s or more), TOUCH for velocity and pressure.',
        'In: PANEL_EV (keys, buttons, 7 encoders, MASTER). PANEL_R every 4 s is the heartbeat.',
        'Out: TILES (changed 16 x 16 tiles, PAL: a tile of the page\'s few flat colours fits 16; a tile with more goes RLE) and LEDS on change, once a second at least.',
    ]),
    section('When it drops', [
        'Fever Dream plays on; nothing in the project changes.',
        'Every FM-1 key or button still down is let go: no stuck note, held step or modifier.',
        'A one-second message, spoken: "FM-1 lost". The FM-1 keeps the last screen 4 s, then shows its own.',
        'The search starts again, last address first. Back: a full screen, the same view, "FM-1 connected".',
    ]),
    w=520,
) + col(
    section('Optional', [
        'Off by default: one Settings row, FM-1: Off / On. Off opens no socket and draws nothing.',
        'Nothing about the FM-1 is saved in a project. Its address is a setting of the machine.',
        'Every FM-1 view shows something Fever Dream already has; no feature lives only on the FM-1.',
    ], '#7BD389'),
    section('What Fever Dream needs added', [
        f'{k("Core, shared")}: an FM-1 surface. Views drawn on a 120 x 120 grid of 16 colours, LED states and words; '
        'FM-1 events turned into the same actions the Move\'s controls call.',
        f'{k("Move host")}: the Wi-Fi link (discovery, TCP, session, keepalive, reconnect) and its status in Settings.',
        f'{k("Page")}: a browser can open no TCP or UDP socket, so the page cannot reach a Wi-Fi FM-1 by itself (decision 1: it gets the FM-1 through the Move).',
        f'{k("Both")}: the Settings row, the lost / connected messages and their words.',
    ], '#7BD389'),
    section('The FM-1\'s controls (RemoteFM1 docs/PROTOCOL.md)', [
        f'27 keys: 16 white {k("W1-W16")} (F3..G5) and 11 black {k("B1-B11")} (F#3..F#5). Velocity and pressure on F3..C5 (20 keys), velocity only above.',
        f'14 buttons: {k("FX SEL ENV LFO EDIT GLO HOME SAVE ARP SEQ PLAY REC OCT- OCT+")}.',
        f'7 endless encoders: {k("SELECT ALGORITHM PRESETS K1 K2 K3 K4")}; and the {k("MASTER")} pot (10 bits).',
        'LEDs on the keys and buttons (4 levels), PLAY\'s green; a 240 x 240 RGB565 screen; the TRS MIDI in (MIDI_IN).',
        'The encoders have no touch: Fever Dream\'s "told on touch" becomes "told on turn".',
    ]),
) + col(
    section('The map, on every view', [
        f'{k("HOME")} TRACK, again KEYS. {k("SEQ")} STEPS, again SESSION. {k("EDIT")} MIX. {k("SAVE")} BROWSE. {k("ARP")} TRANSPORT.',
        f'{k("FX")} the buses (sends 1-3, master) in the TRACK view. {k("ENV")} the track\'s MACROS. {k("LFO")} its modulators. {k("SEL")}: no job yet, dark.',
        f'{k("GLO")} SHIFT. {k("OCT-")} F1 back, {k("OCT+")} F2 OK. {k("PLAY")}, {k("REC")}, {k("MASTER")} as printed.',
        f'{k("B1-B8")} tracks 1-8. {k("B9")} Copy, {k("B10")} Delete, {k("B11")} Mute: held, then a target. {k("W1-W16")} the page\'s steps.',
        f'{k("SELECT")} moves (chain, list, track). {k("ALGORITHM")} the page of four knobs or the step cursor. {k("PRESETS")} the step page or list.',
    ]),
    section('The look: Fever Dream\'s page', [
        'The page\'s colours: navy ground, panels, darker wells, OFF blocks, INK words, the eight track colours (DESIGN-LOOK.md).',
        'Rounded panels with a coloured rim and the name top left in Silkscreen; a picture sits in a well edged in its colour.',
        'Knobs: a cap and a coloured arc; label above, value under. Off is a dark block, on a block of colour; white says now; a lock is a white diamond.',
        'The page\'s own two faces, read from its font tables: Silkscreen on devices, the 5 x 7 face elsewhere. The level chip top right.',
        '120 x 120 of the page\'s dots at 2x on the 240 x 240 screen: the page\'s own chunky pixel, nothing smoothed.',
    ], '#2cc6d2'),
    section('The workflow: Elasticat FM-1\'s', [
        'A mode on each button, tapped again for its next view (HOME: TRACK, KEYS; SEQ: STEPS, SESSION).',
        'The top bar says what a held key does; messages there, no pop-ups. F1 / F2 = back / OK. GLO = SHIFT.',
        'White keys are steps, a held key locks the knobs onto it; ALGORITHM a step cursor; PRESETS the step page; lists on SELECT.',
        'Changed for Fever Dream: one 300 ms hold window (Elasticat 0.4 s); 8 tracks, 3 sends, master; the views are Fever Dream\'s.',
    ], '#2cc6d2'),
)


QUESTIONS = col(
    '<h1 style="margin: 0; font-family: Silkscreen, monospace; font-weight: 400; font-size: 30px">Decisions</h1>'
    f'<p style="margin: 0; color: {DIM}">The open questions, answered by the owner on 12 December 2026.</p>',
    section('Before anything is built', [
        f'{k("1. Who connects the FM-1:")} Fever Dream on the Move, over Wi-Fi. A page served by the Move gets the FM-1 through it; a page running its own engine has none.',
        f'{k("2. RemoteFM14Move:")} whichever tool is running holds the FM-1. They never run at once; Fever Dream never starts on top of a RemoteFM1 tool.',
        f'{k("3. Licence:")} the client part of libremotefm1 is relicensed MPL-2.0 too, and Fever Dream uses it as is.',
    ], '#4bd26b'),
    section('The design', [
        f'{k("4. Text size:")} the page\'s own size, four knobs on screen, as drawn; the turned value also large in the picture\'s readout.',
        f'{k("5. Buttons:")} as drawn. SEL stays dark; ENV = MACROS, LFO = modulators, ARP = TRANSPORT; B9-B11 = Copy, Delete, Mute.',
        f'{k("6. Eight knobs on four:")} the FM-1 gets its own pages of four knobs, set per device; ALGORITHM turns them.',
        f'{k("7. No touch:")} told on turn. The first click names the knob on screen and in speech; the value follows each click.',
        f'{k("8. Steps with locks:")} a trig with locks is lit dimmer than a plain trig.',
    ], '#4bd26b'),
    section('Extras', [
        f'{k("9. The FM-1\'s MIDI in:")} yes, one more MIDI input, "FM-1 MIDI in", off unless chosen.',
        f'{k("10. Speech:")} the Move or the page speaks, with the same Speech setting; with no wheel on the FM-1, Jog speaks while SELECT turns.',
    ], '#4bd26b'),
    section('Follows from 6', [
        'Each device needs an FM-1 page layout (its knobs in fours). Who writes them, and a default for a device without one (its 8-knob pages cut in halves), is for the build plan.',
    ], '#f2d22e'),
)


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'w') as f:
        f.write(text)


def main():
    boards, order = {}, []
    write(os.path.join(PROJ, 'Main.dc.html'), page('Fever Dream on the FM-1: overview', 1720, 1080, OVERVIEW))
    boards['Main.dc.html'] = {'x': 0, 'y': 0, 'w': 1720, 'h': 1080, 'title': 'Overview: link, optional, what to add'}
    order.append('Main.dc.html')
    write(os.path.join(PROJ, 'Questions.dc.html'), page('Decisions', 1120, 1080, QUESTIONS))
    boards['Questions.dc.html'] = {'x': 1800, 'y': 0, 'w': 1120, 'h': 1080, 'title': 'Decisions (were the open questions)'}
    order.append('Questions.dc.html')
    for i, (slug, title, opened, controls, says, lights) in enumerate(SCREENS):
        name = 'S%s.dc.html' % slug
        write(os.path.join(PROJ, name), screen_board(slug, title, opened, controls, says, lights))
        boards[name] = {'x': (i % 3) * 1200, 'y': 1440 + (i // 3) * 840, 'w': 1120, 'h': 720, 'title': title}
        order.append(name)
    canvas = {'v': 3, 'createdOnFiles': {'v': 1, 'at': '2026-12-12T21:30:00Z'},
              'title': 'Fever Dream on the FM-1 (RemoteFM1 Wi-Fi)', 'launch': {'view': 'canvas'}, 'pages': [],
              'boards': boards, 'order': order,
              'notes': {'views': {'x': 0, 'y': 1180, 'text': 'The views on the FM-1 (240 x 240, at 2x)',
                                  'kind': 'title1', 'maxW': 3520}},
              'designSystems': []}
    write(os.path.join(PROJ, 'canvas.json'), json.dumps(canvas, indent=1))
    print('wrote', len(order), 'artboards')


if __name__ == '__main__':
    main()
