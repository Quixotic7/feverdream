# Third-party notices

Feverdream's Move host follows two MIT-licensed projects.

- **Schwung** (https://github.com/charlesvestal/schwung, MIT, Copyright (c) Charles Vestal): the SPI page layout
  and the standalone launch contract used in `plat/move/plat_move.c` and `module/standalone`; and its contract with
  its speech program, restated in `plat/move/tts_shm.h` from its `src/host/tts_shm.h` and kept in
  `plat/move/voice.c` as its `src/host/tts_client.c` keeps it. Feverdream starts that program (`schwung-tts`, which
  Schwung installs and which links eSpeak NG, GPL-3.0-or-later) as a program of its own and links none of it.
- **schwung-movy** (https://github.com/DimaDake/schwung-movy, MIT, Copyright (c) 2026 megadake): the shape of the
  host (one transfer a block, the screen a slice at a time, the real-time audio thread) and the root helper
  `plat/move/heal.c`, which is cut down from its `host/heal/heal.c`.

`plat/move/` and `plat/sim/` come from EvilGenius for Move (https://github.com/Quixotic7/evilgeniusmove), by the
same author as Feverdream. `plat/move/voice.c` comes from RemoteFM1 for Move
(https://github.com/Quixotic7/remoteFM14Move, `src/announce.c`), by the same author.

The screen's typeface is Ableton Move Designer's Pixel 5x7 (`design/tools/fonts.json`).

The page's face for the words on a device is **Silkscreen** (https://github.com/googlefonts/silkscreen, Copyright
2001 The Silkscreen Project Authors, SIL Open Font License 1.1, no reserved font name). `web/js/silk.js` is its 8 px
size read out as a table of dots, a Modified Version under that licence; the licence is in that file in full, and
that file alone is under it.
