# High refresh rates (90/120/144/240 Hz) by frame interpolation

Status: steps 1 to 3 done (Aurora backend). An optional setting, off by
default: Frame rate on the settings page (F1), `framerate=` in
`settings.txt` in Aurora's user folder (by the memory cards), or
`$TTYD_FRAMERATE`: `60` (off), `90`, `120`, `144`, `165`, `240`, ... or
`display` (the rate of the display the window is on). The rate is shown as
set, at most 8 frames per game frame: a rate that isn't a multiple of 60
gets its share of frames per game frame in turn, the remainder carried
(144 Hz: 2, 2, 3, 2, 3, ...), each game frame's spaced evenly across it
(`portInterpFieldBegin`). Before 0.6.0 the rate was rounded to the nearest
multiple of 60, so 144 and 165 Hz screens got 120.

## The constraint

TTYD's logic runs once per frame at 60 Hz (NTSC): movement speeds, animation
steps, script waits (`WAIT_FRAMES`), timers and battle action commands all
count frames. Running the logic faster would run the game faster, so the
logic stays at 60 Hz and Paper Cut draws extra frames in between.

## Replay: the game draws once a frame (`port/src/aurora/interp_replay_aurora.c`)

Redrawing (below) runs the game's draw code again for every in-between frame and for stereo's
second eye, so draw code with side effects ran twice (Art Attack's capture was freed under its
second draw). With replay the game's draw code runs exactly once per game frame:

- Aurora records the frame (patch 0078: every FIFO byte, and a list of events: matrix,
  projection and channel colour loads, the TEV colours, each draw's direct vertices, each vertex
  array as its draw read it; arrays unchanged since the frame before are shared with it).
  `dispDraw` tags each draw-list entry's commands with its identity (callback, parameter,
  camera).
- At the retrace the game's picture is kept; each in-between frame is the recording fed through
  Aurora again, every event paired with the frame before's by (identity, kind, register,
  occurrence) and blended: position matrices by rotation (slerp), scale and translation; the
  rest element by element. An entry whose count of something changed (a particle born or gone)
  is paired by place instead. A camera cut, a map change or a jump is drawn as recorded.
- Stereoscopic 3D: the game draws the right eye; the left is the recording replayed with the
  eye's shift on the 3D cameras' matrices.
- Split screen (docs/PLAYERS.md): the game's frame holds both views, the second drawn as a
  redraw that changes nothing into the other half; its draws are tagged apart, so each view's
  events pair with the same view's in the frame before, and the draw-once check leaves them out.
- A replay runs no game code, asks for no readbacks, makes its EFB copies into textures of its
  own and defers texture frees until its recording is let go. Port passes inside the frame
  (ray-traced lighting, bloom) are left out of the recording and run again at their place.
- A frame Aurora can't replay (memory moved under its draws, a draw outside the FIFO) gets no
  in-between frames (logged once per reason). Past the memory cap (128 MB a frame, 24 MB on
  phones) a frame isn't replayed; a second of that turns the redraw path on for the run.

When: the `interp_replay` setting in `settings.txt` (0 redraw, 1 replay, 2 automatic, the
default). Automatic replays only stereo's second eye at 60 Hz; every higher frame rate redraws.
A replayed frame costs Aurora's command processor the whole frame again: on an RTX 3090 at 120 Hz
in Rogueport a frame shown took about 7.7 ms of its 8.33 ms slot by replay, against about 2.3 ms
by redraw. The redraw path's draw code with side effects is kept to once a game frame
(`portInterpInBetween`, `portInterpKeep`, the `interp_audit` scenarios below).

With vsync off and a frame rate above the display's refresh (120 Hz on a 60 Hz screen), frames
are presented as they come (Immediate, as the variable refresh rate setting does), not Mailbox:
Direct3D 12 could hold a Mailbox present to the screen's refresh, Aurora's next frame then waited
for a frame slot, and the game's frame came about 7 ms late after each in-between frame (a
1-2/15 ms judder in some runs, whichever path drew the in-between frames).

Tests: `TTYD_INTERP_MODE=replay|redraw` (over the setting);
`TTYD_DRAWONCE_STRICT=1` stops a run when a draw-list entry is drawn twice in a game frame (the
check runs on every run, and `[drawonce] FAIL` fails any test pass scenario; the automatic
mode's own redrawing is counted, not failed); `TTYD_INTERP_STATS=1` logs the recording's size
and the pairing and replay times; `TTYD_LATENCY_LOG=1` the time from a frame's logic to its
picture shown; `TTYD_TEST_BEHIND=N` a GPU behind as keep game speed meets it, in `TTYD_FAST` runs
too: every Nth drawn frame's in-between frames left out and the game frame after it run undrawn
(`flicker_*_phone_120_behind`: a frame run undrawn runs no scene passes, dispdrv.c; before, the
remake rooms' light ran on it and every picture after one came out darker on a phone at 120 fps).

## Redraw (`port/src/aurora/interp_aurora.c`): the in-between frames of 120 Hz and up, and stereo with them

The game draws (`marioStDisp` -> `camDraw`), then runs its logic. So at the
retrace (`VIWaitForRetrace`, `vi_aurora.c`), Paper Cut holds the state it has
just shown (frame N, kept in a snapshot) and the next one (N+1, live, after
`viPostCallback` has advanced the render clocks). Instead of recording and
replaying GX draws, an in-between frame **draws the live scene again** with
the game's own draw code, after blending toward the snapshot:

- **The render clocks** (`renderTime`, `renderFieldTime`, `systemLv0-3Time`):
  skinned models are posed from them (`animPoseMain` computes the pose from
  the clock, it does not step it), so characters are posed at the in-between
  moment: smooth animation without touching vertex data.
- **Every camera's** view and projection matrices, eye and target.
- **The positions** of Mario, the partners and the field NPCs: the draw code
  builds their matrices from these.

Then it puts everything back. Anything that jumped is drawn as it is now (a
camera moving more than 250 units, an actor more than 150, a map or battle
change, the NPC table set up again). The draw repeats `camDraw` without
`camLetterBox` (which advances the cutscene bars) and keeps the draw list as
the game left it (its own frame sorts it with an unstable sort, then
`dispReInit`).

Frame timing: each game frame is presented at its field's start and the
in-between frames evenly through the field (`SDL_DelayPrecise`). In-between
frames run after the game's frame N+1 is computed, so at 120 Hz the image is
half a game frame (8 ms) behind the logic.

## Rates that aren't a multiple of 60: undrawn game frames

At 144 Hz (2.4 frames shown a game frame) the frames shown fall at the display's even pace, so a game frame that
starts between two of them runs undrawn (`portInterpOffGrid`, `battery_aurora.c`): four game frames in five. What
the game's own draw did for each game frame is done for those as follows:

- **Draw-time steps** (everything kept with `portInterpKeep`, the counters behind `portInterpStepsHere`, the sounds
  behind `portInterpPlaysHere`): the first in-between frame after an undrawn game frame stands in for its draw
  (`portInterpCommitNext`, from `vi_aurora.c`): what its draw code stepped stays stepped, and `portDrawFrames`
  counts from it (`portBatteryCommit`; the poses' paper turn, which every in-between frame puts back, counts the
  game's own draws, `portDrawFramesPose`). Before, the battle menu's ring, its lists, the arrows' bob, the glyphs'
  pop, a message window's scroll and the like moved in the drawn game frames only: at a fifth of their speed.
- **Held regions** (`portInterpHold`): at each game frame's end in a battle, each region a draw held is copied again
  as the next game frame's draw will find it (`holdsAhead`), so an undrawn frame's in-between frames draw an action
  command as the game frame shown, not live.
- **Blended at last**: Mario's, the partners' and the field NPCs' facing, rotation, scale and draw offsets (the
  spin down a pipe, the Spin Jump), the screen fades' progress, and the message windows' alpha
  (`interp_regions_aurora.c`). At 120 Hz these stepped evenly on the game's frames; at 144 Hz they stepped by 2 and
  3 frames shown in turn.

`$TTYD_INTERP_144_FIX=0` (tests) turns all three off. The testpass group `hz144` plays them at 144 Hz with every
frame shown captured and checks the pacing (`pace_check`: no long runs of unchanged frames while something moves,
even steps); `hz144_detects` runs the same with the fixes off and fails as expected.

Hitches (a room's load, a battle's set-up) at any rate above 60 (`vi_aurora.c`): keep game speed's measure reads
each frame shown against its share of a field (6.9 ms at 144 Hz), so a 40 ms load frame counted 2.4 times over, and
the two or three of a room change flagged a GPU that keeps up as overloaded: in-between frames left out and game
frames run undrawn for a fifth of a second after each pipe or door. A frame shown over twice its share is now a
hitch, not measured (unless 8 come in a row: a GPU that slow), and a game frame over a field late while not
overloaded starts the clock again from now instead of catching up (its in-between frames all sent at once, then,
with vsync's queue full, late for good). Neither applies at 60 Hz, on the tests' virtual clocks or while
fast-forwarding.

## On the real clock (0.7.1)

The test pass's runs use `$TTYD_FAST`'s virtual clock, where every frame is on time; three things went wrong only on
the real one, at rates that aren't a multiple of 60 (144, 165 Hz):

- **A new draw on an undrawn game frame** (`battery_aurora.c`): any draw callback new in the list (an effect's first
  puff, a menu, a room's floor, a block) drew the game frame and showed it at its own time, off the display's grid,
  its in-between frames spread over it alone. A walk in Rogueport at 144 Hz: Mario's step 0.24 and then 1.6 of his
  even one at each dust puff. Now such a frame stays undrawn and the in-between frames around it show the new draw
  (the first standing in for its draw); only a pass whose work is the game's own frame's alone draws it (extdrv's
  and the Punies' textures, and the captures registered with `portInterpOwnFramePass`: the images' shadows, Art
  Attack, Supernova, Kiss Thief).
- **Little time for an undrawn game frame's first in-between frame** (`vi_aurora.c`): it is due 1/12 to 1/3 of a
  refresh after the game frame's start (1.4 to 5.6 ms at 144 Hz) and was drawn only from that start, so a slower GPU
  missed its refresh with it a dozen times a second. Its logic is already done: its in-between frames are drawn from
  the refresh before, each still handed over at its own time.
- **A frame handed over a whole refresh late** (`vi_aurora.c` `lateDrop`): it showed its slot's moment a refresh or
  more later and took the next frame's refresh. It is left out now (counted in `[pacing] N in-between frames left out
  a refresh late`); keep game speed's own drops (`catchUpDropAt`) only came once the GPU was found behind.

`$TTYD_INTERP_SMOOTH_FIX=0` turns all three off (0.7.0's behaviour). `$TTYD_SMOOTH_LOG=N` (`smooth_log_aurora.c`)
logs N frames shown from game frame `$TTYD_SMOOTH_FROM`: when each was handed over and due, its slack (drawn how long
before its slot), and the camera's eye and Mario's position it drew. `tools/port/smooth_check.py <log>` reads them:
the step from frame to frame in a pan or walk, frames off the display's grid, the slack by kind and place, and a
model of a vsync screen (FIFO: each frame takes the first refresh after it is ready and after the one before) with the
share of refreshes whose step of game time is uneven, from the frames as handed over and as due. The rows
`smooth_walk_144_grid` (the virtual clock, the schedule itself) and `smooth_walk_144_real` (the real clock: run it
on a machine that isn't busy) use it through `smooth_check`.

What still stepped on the game's frames in the in-between frames (0.7.1), now drawn t of the way to the next:

- **The map's animations and moving parts** (`interp_map_aurora.c`): at each game frame the time of every playing
  map animation and every part's script transform (`mapObjRotate`/`Translate`/`Scale`) are kept; an in-between frame
  evaluates each animation at its blended time (a loop's wrap followed): its joints' matrices and its material
  (texture scroll), alpha and light tracks (`mapdrv.c` `portMapAnimTracksAt`), blends the script transforms (a turn of
  over 90 degrees or a move of over 150 in a frame drawn as it is), and computes every part's world matrix again,
  all put back after the frame (`portInterpKeepAlways`).
- **Draws that move by the frame count** (`portInterpRetraceF`): the map's pulses and its light-ortho wave
  (`mapdrv.c`), the environment's turning texture and sine texture generation and the water's scroll (`envdrv.c`),
  the Shadow Sirens' tails (`himo.c`).
- **Effects and menu figures that move by the frame count in their draw code** (`port/interp_clock.h`
  `PORT_RETRACE_F()`): the speech bubble's light and turn (`eff_fukidashi.c`), particles' turns
  (`eff_particle.c`), the sleep marks' sway (`eff_sleep.c`), the splash's and torch's texture scrolls
  (`eff_splash.c`, `eff_torch.c`), the N64 magic bolt's colour pulse (`eff_magic1_n64.c`), the pause menu's Mario,
  partner, book and journal figures' loops (`win_mario.c`, `win_party.c`, `win_root.c`, `win_log.c`) and the journal
  map's arrows' bob. Blinks and every-N-frames spawns keep the game's count.
- **The menus' eased places** (`interp_regions_aurora.c`, `REGION_MENU`): the pause menu's tabs, windows, help box
  and sort menu, the Party wheel's turn, the lists' scrolls, the journal's pages, map and Crystal Star carousel, and
  every open list's hand and scroll (`winmgr.c` `portWinMgrSelectSlot`); they slide up to about 160 a frame as a
  window comes in, so their jump limit is 300 (a window put back off screen jumps 360 or more).
- **The remake's clips** (`portInterpFrameT`): the room's idle loops, its material animations, the records' clips and
  a translucent wall's fade play from `statFrameF()` (the remake's frame plus t), the battle theatre's pieces t of the
  way from the frame before.

`$TTYD_INTERP_SMOOTH_FIX=0` turns these off too. The smooth log follows them: `$TTYD_SMOOTH_MAPOBJ=<part>` (a map
part's point; the map's playing animations are listed), `$TTYD_SMOOTH_MAPMAT=<material>` (its texture scrolls),
`$TTYD_SMOOTH_MENU=1` (the pause menu's places), `$TTYD_SMOOTH_DRAWCLOCK=1` (the count the last `PORT_RETRACE_F` draw
saw) and `$TTYD_SMOOTH_REMAKE=1` (the frame of the last remake idle loop
drawn), each read by `smooth_check` as frames that repeat the one before mid-motion (`max_part_still`). Rows:
`smooth_map_anim_144`, `smooth_menu_144`, `smooth_drawclock_144`, `smooth_walk_144_remake`, each with a `_detects`
row.

## Purity: in-between frames must not change the game

The logic never runs for these frames, but the game's draw code also writes
state, which a redraw must not change:

- **Caches**: poses, skinned vertex buffers, shadow raycasts, matrices. These
  are recomputed by the next real frame before anything reads them.
  `animPoseMain`'s incremental keyframe deltas add up the same either way.
- **Counters stepped per draw**: the HUD's blink timer (`statusWinDisp`) and
  the message window's background scroll (`windowdrv.c`). These skip their
  step while `portInterpInBetween()` is true.
- **Work stepped or one-shots taken in draw code**: the battle menu ring and its lists (scroll, rows, arrows), unit
  blur trails, the glyph pop, the sys/parlor titles, the Glitz Pit screens,
  water's first-draw flag, the parlor timer, every action command's icon
  slide (one wrapper in `battle_ac.c` for all of `ac_*.c`), Clock Out's
  gauge pulse, the aiming command's afterimages, the shops' coin and Shine Sprite
  tallies, the coin window's count (the inn, the shops), the Pianta Parlor's token count, the opening storybook's text
  window fade, the title's Press Start pulse, the file select's mask, the
  level-up blink, the yes/no cursor's glide, the TEC soft fade, the motion
  blur's capture switch, Fahr Outpost's cannon sight, the Great Tree's Puni
  marks and three Paper Mario 64 effects (smoke colour, flame scroll, star
  trail). These are kept with `portInterpKeep(p, size)` at the top of the draw
  and put back after the frame. Sounds started in a draw (the coin tallies'
  ticks, the parlor count, the audience's throw warning) play only in the game's own frame. Vivian's ribbon
  builds its spline on the stack in such a frame (no map heap blocks). Captures (`imgCapture_Prim`, Art Attack's and Supernova's screen
  captures), Art Attack's cut-out (which frees its capture once drawn), Kiss
  Thief's screen copy (a 285 KB block each time), the movie's decode (the
  attract demo, the digest map: else the movie ran at the frame rate's
  multiple) and Luigi's pose flip skip in-between frames: the game's own frame
  after them draws the same list again. A frame whose draw makes extdrv's or the Punies' textures gets no in-between
  frames.
- **Timed play, held**: an in-between frame draws the game frame computed next with its positions and cameras
  blended back toward the one shown, so anything not blended was drawn as that next frame, up to a frame early.
  For what a press is timed by, that moved the cue: an action command's gauge, arrow and reticle, a Star
  Special's game, the slot reels and Fahr Outpost's cannon sight came early and stepped unevenly by the frame
  rate. Their state is held instead (`portInterpHold(p, size)` at the top of the draw, before what it steps): the
  game's own draw copies it as the frame shown has it, and each in-between frame draws that copy (put back after),
  so they move on the game's frames only, as at 60 Hz. One helper covers every command and Star Special
  (`portBattleAcHold`, battle_ac.c: actionCommands and the special moves' work past it); a command set up since
  is drawn as it is. The game's logic (the windows, the presses read, the Stylish and Superguard checks) runs once
  a game frame and never saw the frame rate.
- **Poses**: the pose table and each drawn pose's keyframe, vertex and world
  buffers are kept and restored (`animPoseInterpBegin/End`, animdrv.c). Pose
  state is only a cache when every real frame draws the pose again, and the
  paper turn steps per draw.
- **Random numbers**: text shakes its glyphs with `irand` while drawing. The
  game now uses the GameCube's own `rand` (MSL's LCG, `ttyd_rand`), the same
  sequence on every host, and its state is put back after the frame.
- **The smart heap**: frame-temporary blocks (`smartAlloc` type 3) come from
  a scratch arena in in-between frames, so the heap's layout, compaction and
  file eviction are as without them. A safety net under the rest: the game
  heaps' frees (`smartFree`, `__memFree`, `_mapFree`) in an in-between frame
  are held and done after the game's next own draw (`marioStDisp`,
  memory.c), so a draw callback that frees what it draws with can't have the
  game's own frame use freed memory; a pose released while such a frame is
  drawn is released after it, and none is made in it (`animPoseEntry`
  returns -1: Paper Cut's stand-ins make theirs in the game's frame).
- **The draw list's order**: kept, see above.
- **The `$TTYD_FAST` virtual clock**: it advances 1 us per read, so it is put
  back after the in-between frames.
- **Aurora's FIFO thread** (#118): Aurora reads what a draw uses (posed vertex
  arrays, matrix arrays, textures) from game memory when its thread gets to
  the draw, behind the game. The game's own frame waits for it
  (`DEMODoneRender`'s `GXDrawDone`) before its logic writes again; an
  in-between frame waits for it (`AuroraGXSync`) before putting anything back.
  Without the wait, a footstep puff first posed by the in-between frame drew
  from its vertex buffers as allocated (triangles jutting about).
  `$TTYD_INTERP_FIFO_CHECK=1` checks it (`[interp-fifo] ...`: frames put back
  with the thread still drawing); `$TTYD_INTERP_FIFO_SYNC=0` leaves the wait
  out (the testpass group `gh118`).

`$TTYD_INTERP_AUDIT` (Windows, `interp_audit.c`) finds such writes during in-between frames:
- the game heaps are made read-only and each write is trapped and reported by function, line and two callers;
- the executable's globals are diffed and reported by name;
- the net check: once the frame's draw is over and what it changed is put back (poses, random numbers,
  `portInterpKeep`), each written heap page is compared with itself before the frame's first write to it, and
  each word still different is put down to its last writer: `[interp-audit] net writer ...` (and `net global`).
  A net site is a draw that changed the game, unless it is a cache the next real frame computes again.
- `TTYD_INTERP_AUDIT=N` audits one in-between frame in N (a long run's pace: each audited write traps).

It runs on single runs, testpass runs (`--env TTYD_INTERP_AUDIT=1 --set framerate=120`) or across a sweep:

    TTYD_INTERP_AUDIT=1 TTYD_FRAMERATE=120 python tools/port/map_sweep.py \
        build-pc-jp-aurora/ttyd-jp.exe data/G8MJ01 --disc <iso> --collect '\[interp-audit\]'

`tools/port/interp_audit_check.py <logs or a testpass run's folder>` fails on any net site not in
`tests/port/interp_audit_allow.txt` (the caches, each with its reason). The testpass group `interp_audit`
(the opening, the title and file select, a battle's action commands and Kiss Thief, every Star Power, and
full-run segments with the cannon, the Punies and a level-up) runs at 120 Hz with the audit on and fails on its
own on any net site the allowlist doesn't name (`interp_audit_check.py --update-scenarios` writes the allowlist into
them as two `log_must_not` patterns: run it after changing the list), and `local_ci.py --only interp` runs the group
and the check (Windows).

Check: with the setting on, every capture of a real frame and the whole trace
are byte-identical to the setting off (the gor_01 walk, 4:3 and 16:9). Across
every map's last frame, 10 of the 256 maps whose captures repeat between two
runs with the setting off still differ slightly at 120 Hz (the Glitz Pit
screen, Pianta Parlor, Excess Express, a few others): next for the audit. `$TTYD_SHOT_INBETWEEN=k` captures the
k-th in-between frame after each `$TTYD_SHOT` frame instead (a walk in
`gor_01`: the scene sits exactly halfway, 3 px from each real frame 6 px
apart).

## Next steps

| Step | What | State |
|---|---|---|
| 1 | Present at the display rate | done |
| 2 | Camera interpolation (+ clocks, so skinned poses; actor positions) | done |
| 3 | Other moving objects: battle units, items, map objects (`mobj`), effects, HUD slides and fades | done |
| 4 | Skinned vertices | covered by the clocks |
| 5 | A settings page; per-system exclusions; VRR | |

Step 3 (`port/src/aurora/interp_regions_aurora.c`) keeps regions of memory at
each game frame and blends them for the in-between frames, then puts them
back:

- **Effects** (particles, sparkles, smoke, the weather, the battle's dust):
  each effect's own data, by its layout: only the words its structs declare
  f32 (f32, Vec, Mtx, and arrays and structs of them). Each effect file ends
  with a table of them per callback, written from the file's structs by
  `tools/port/gen_eff_layouts.py` (offsetof, so the compiler places them;
  `--check` fails on a table out of date, `--report` lists them) and found by
  the effect's callback (`port/include/port/eff_layout.h`). A packed colour,
  a flag or an id is drawn as the game frame has it, and an effect the script
  can't place gets no table and isn't blended. Before 0.6.0 any word that read
  as an ordinary float in both frames was blended: a colour's bytes (an alpha
  of 48-79 in its top byte) could pass for one and flash for an in-between
  frame. Blended while the slot holds the same data and callback.
  `TTYD_INTERP_CHECK=1` checks every in-between frame: an effect's bytes
  outside its f32s must be as one of the two game frames has them
  (`[interp-check] FAIL`), with a count every 600 frames; it also names each
  word the old guess would have blended (`[interp-check] guess`). The
  `interp_check` testpass group runs it (Petal Meadows at 144 Hz, Fahr
  Outpost's snow, a battle's effects).
- **Items** (position, scale) and **map objects** (position, scale,
  rotation): blocks, switches, platforms that move as objects.
- **Battle units and their parts**: position, offsets, rotations, centre,
  scales.
- **The HUD**: the status window's slide in and out, and each window's alpha,
  zoom and turn (`winmgr.c`): fades and pop-ins.

A value that changes by more than 150 in a frame (a jump, an angle wrapping
from 359 to 0) is drawn as it is now. Map geometry that moves through its
own matrices (`mapdrv.c` animations) still moves at the game's rate, as do
menus drawn from integer positions (the pause menu's cursor).

## Risks

- A draw function that steps state not yet found by the audit (it reports
  only what the swept content draws).
- Cost: the scene is drawn 2-4 times per game frame; fine on desktop GPUs,
  maybe not on older phones (the setting is per device).
