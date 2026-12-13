# Fever Dream's session and arranger, reviewed

*By Thaddeus Nettle, "the internet's loudest effects pedant". Thaddeus is made up. The scores are his. The checks are real.*

## Opening

These are not devices. They are the two rooms the whole song lives in: the session, where clips are launched, and the arranger, where they are laid along a timeline. If these two are wrong, it does not matter how good the synths are.

One of them is solid. The other is a sketch pad that thinks it is a timeline. Each score is out of 10.

## The reviews

### SESSION — 7.5/10

Eight tracks, sixteen clips a track, and a scene for each row, with names. A click launches a clip on the next bar, a scene launches a whole row, and each track has a stop button plus one that stops everything. Launches land exactly on the bar, every track on the same tick, which is the one thing a session must get right. Right-click gives rename, copy, paste and delete, and undo brings a deleted clip back. What is missing is choice. A launch is always the next bar, a bar is always four beats, and there is one tempo for the whole project. There are no follow actions, a scene can be named but not copied or moved, and I found no way to drag a clip to another slot.

*Checked in the engine:* a clip launched 0.4 of a bar in began at bar 2.000; a scene launched part way through a bar started two tracks on the same tick and stopped the track that had nothing in that row. *From the code:* the engine can launch at once, but the page always asks for the next bar. The FILL condition can be held only from the Move; the page has no fill, so there a FILL step never plays.

### ARRANGER — 6/10

Each track is a row and time runs across in bars. Drag along a row to lay down a clip, drag an item to move it, drag its right edge for its length, drag on the ruler for a loop. You can also record the session straight onto the timeline, bar by bar, with the mixer's level, pan, sends and mute written as lanes. And the song exports as a sound file from first bar to last with three seconds of tail. That is a complete path from jam to file, and it works. Now the limits. An item is a clip on repeat, never a copy, and everything is whole bars. Start or loop in the middle of an item and its clip plays from its own first bar, not from where the song is. Opening the timeline also switches playback to it and turns recording off, so you cannot watch the session being written.

*Checked in the engine:* a two-bar clip laid over bars 1 to 4 played right from bar 1. Started at bar 2, it played the clip's first bar there. With a loop on bar 2 alone, every pass played the clip's first bar. A session recorded with launches part way through bars came out as whole-bar items: clip 1 on bars 1 to 5, clip 2 on bars 6 to 7. *From the code:* 64 items a track, 512 lane points a track, five mixer values and no device values on the timeline. In the page I found a way to clear a lane but not to draw one, and no copy, split or left-edge trim for an item.

## What would lift each

**SESSION**
- A launch setting: at once, next beat, next bar. The engine already has "at once".
- A fill button in the page, so FILL steps work there too.
- Scene copy, insert and delete.

**ARRANGER**
- An item entered part way should play from where the song is. This is the one that makes looping a section sound wrong.
- Let the timeline be seen while the session is written to it.
- Drawing and moving lane points by hand, and copy for items.

## How this was made

This part is not Thaddeus. I am an AI. I cannot hear, and I did not use the page by hand.

**What I did**

1. Read the launcher, the arrangement and the clock in `core/seq.c`, the commands in `core/cmd.def`, and the session and arrange views in `web/js/main.js` (their layout code, tips and right-click lists).
2. Built the engine's C natively in a scratch folder and drove it with the same commands the page sends.
3. Checked launches against the bar, a timeline entered part way, a loop inside an item, and a session written to the timeline, by reading the tick of every note the sequencer started.

**What was not judged**

- How either view feels to use. I read the page's code; I did not click through it.
- "I found no way" means no such control in the code I read. It is not proof that none exists.
- The song export was read in the code, not run.
- The session and the timeline on the Move. Nothing was tried there.
