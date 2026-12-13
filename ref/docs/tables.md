# kind tables

Stage `ref/stages/tables.mjs`. One `tables` case, one file `tables.json` with all the tabular data from `dsp.js`.

- `params`: `{ counts: { styles, hats, genres, lanes } }`.
- `files.tables`: `tables.json`, an object with these fields (names as in JS):
  LANES, HUE, HINT, BLURB, GENRES, STYLES, HATS, SOURCE, NEUTRAL, SNAPS, LOOSE_MS, MAXSTEPS, RK, DEMOS (public, `dsp.js:1204`);
  ACC (`:487`), LEN (`:645`), GM (`:1107`), LOWF (`:152`), BAND (`:177`), NOTE_NAMES (`:1105`) (internal, through `T.__int`);
  additionally LOWB, GROW (`:177`), PERC (`:713`), KIT_HINT (`:1108`), SOURCE_CURVES (`:528`).
  The key order of the objects is kept; for STYLES, HATS and DEMOS the key order matters (picking a style "by dice" goes by the index in
  `Object.keys`), so it is duplicated by the lists `STYLE_NAMES`, `HAT_NAMES`, `DEMO_NAMES`.
- `PITCH` is local to `soundDice` (`dsp.js:949`), it is not in the file.
- The tables contain no functions and no non-numeric values (the stage fails if it finds any).

The style curves are stored as `STYLES[name].curves.<density|offbeat|repeat>`: arrays of `[x, y]` pairs (as `dsp.js` stores them). `HATS[name]`: `{ line, rolls }` or `null`
(a name without a figure). C++ comparison: exact.
