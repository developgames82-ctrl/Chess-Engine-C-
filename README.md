# Qt Chess — C++ chess engine with a Qt GUI

A complete chess program written in C++17:

- **`chesscore`** – a chess engine library with no GUI dependencies
- **`chess-gui`** – a Qt Widgets desktop application (Qt 6 or Qt 5.15) with a roster of
  bots to play, bot chat, and a full **Game Review** (accuracy, move classifications)
- **`chess-uci`** – the same engine as a UCI command-line engine, usable in Arena, CuteChess, BanksiaGUI, etc.
- **`chess-tests`** – a self-contained test suite (perft, rules, notation, search, PGN)

![Board](docs/screenshot.png)

| Pick a bot | Game Review |
|---|---|
| ![Bots](docs/bots.png) | ![Review](docs/review.png) |

## Features

### Rules
All rules of chess are implemented: legal move generation, castling (with all
check conditions), en passant, promotion (with under-promotion), check,
checkmate, stalemate, fifty-move rule, threefold repetition and insufficient
material. Move generation is verified with perft against the standard
reference positions.

### Engine
- Bitboard board representation with magic bitboards for sliding pieces
- Zobrist hashing, incremental make/unmake
- Iterative deepening, aspiration windows, principal variation search, **MultiPV**
- Transposition table (mate-score aware)
- Quiescence search with SEE pruning and delta pruning
- Null-move pruning (with zugzwang guard), reverse futility pruning, razoring,
  futility pruning, late move pruning, late move reductions, check extensions,
  internal iterative reductions, mate distance pruning
- Move ordering: hash move, MVV-LVA + static exchange evaluation, killer moves,
  counter moves, history heuristic
- Tapered evaluation (PeSTO piece-square tables) plus pawn structure (passed,
  isolated, doubled pawns), mobility, bishop pair, rooks on open files, king
  safety and pawn shield, endgame scaling and mop-up
- Time management for `wtime/btime/winc/binc/movestogo`, `movetime`, `depth`,
  `nodes` and `infinite`

### Bots
21 opponents from **250 to 3000** rating, grouped into Beginner, Intermediate,
Advanced, Master, Personalities and Engine. Every bot has:

- a **rating-calibrated skill model**: search depth/time, a softmax temperature
  over the engine's MultiPV candidates (so weaker bots pick slightly or clearly
  worse moves), an "intuition" chance of playing a natural-looking move without
  calculating (grabbing material, giving checks), and a chance to overlook mate
  in one. In self-play each step up the ladder beats the one below it
  (`250 < 550 < 850 < 1200 < 1500 < 1800 < 2200`, 8–10 out of 10 games)
- a **personality**: style weights for aggression, greed, caution, queen and pawn
  moves, trades and even king walks. *Gambit Gus* gives away pawns for the attack,
  *The Wall* trades everything, *Queen Bee* brings her queen out on move two,
  *King Bongo* marches his king up the board, *Pawnstorm Pete* pushes pawns
- an **opening repertoire** (and the general opening book, followed deeper by
  stronger bots)
- an avatar, a bio and **chat**: the bot greets you, reacts to your blunders and
  good moves, to its own mistakes, to checks, and to the result

Play them with *Play Bots* (`Ctrl+B`): choose White, Black or Random, a time control
and **assisted mode** (hints, takebacks, evaluation bar and analysis allowed) or not.
Bots take a human-like amount of time to move.

**Your rating:** non-assisted games against bots are rated. You start at 800 and
your rating moves with the Elo formula after every win, draw or loss (faster during
your first 30 games). It is shown next to your name and in the game-over dialog;
*Game → Reset My Rating* starts over. Assisted games, and games where a bot moved for
you (*Move Now*), are unrated. You can **resign** or **offer a draw**
(bots accept when they aren't better). Bot vs Bot games are available from *New Game*.

### Game Review
After the game (or any time from the *Game Review* tab / `Ctrl+R`) every position is
analysed with the engine and each move is classified as **Brilliant** (a sound
sacrifice), **Great** (the only good move), **Best**, **Excellent**, **Good**, **Book**,
**Inaccuracy**, **Mistake**, **Miss** (failing to punish a mistake), **Blunder** or
**Forced**, based on the change in winning chances. The review shows:

- **accuracy** for each player and an estimated **game rating**
- the number of moves in each class, an **evaluation graph** (click to jump)
- for every move its classification icon (in the move list and on the board), the
  evaluation before/after and the **best move** as an arrow
- *Key move* buttons to jump between the critical moments

### Openings
A table of over 180 named openings with ECO codes (validated by the tests) names the
opening as you play, recognises transpositions, marks book moves in the review and
feeds the bots' opening book.

### GUI
- Player panels with avatars, ratings, captured pieces and material balance, clocks
- Evaluation bar (assisted mode, analysis, review, or always via *View*)
- Board with drag-and-drop **and** click-to-move, legal move markers,
  last-move and check highlighting, coordinates, board flipping
- Promotion piece picker
- Play as White or Black against a bot, human vs human, or bot vs bot
- Chess clocks with several time controls (with increment), loss on time
- Move list in SAN, click any move to jump to that position; take back / forward
- Hints (shown as an arrow), "Move Now", and an infinite **analysis mode**
  showing evaluation, depth, speed and principal variation
- Load/save games as **PGN**, load/copy/paste **FEN**
- Settings are remembered between sessions

## Building

Requirements: a C++17 compiler, CMake ≥ 3.16 and Qt 6 (or Qt 5.15) Widgets for the GUI.

On Debian/Ubuntu:

```bash
sudo apt install build-essential cmake qt6-base-dev
```

Build:

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
```

```bash
cmake --build build -j
```

If Qt is not found the engine, UCI binary and tests are still built
(the GUI can be disabled explicitly with `-DBUILD_GUI=OFF`).

On Windows/macOS point CMake at your Qt installation, e.g.
`-DCMAKE_PREFIX_PATH=C:/Qt/6.7.0/msvc2019_64`.

## Running

```bash
./build/chess-gui
```

The bot selection screen opens at start-up. Keyboard shortcuts: `Ctrl+B` play bots,
`Ctrl+R` game review, `Ctrl+N` new game, `Ctrl+Z` take back, `Ctrl+Y`/`Ctrl+Shift+Z`
forward, `Home`/`End` first/last position, `Ctrl+M` engine move now, `Ctrl+H`
hint, `Ctrl+A` analysis, `Ctrl+F` flip board, `Ctrl+S` save PGN, `Ctrl+O` open PGN.

### UCI engine

```bash
./build/chess-uci
```

Supported commands: `uci`, `isready`, `ucinewgame`, `setoption name Hash value N`,
`setoption name Clear Hash`, `setoption name MultiPV value N`,
`setoption name UCI_LimitStrength value true` + `setoption name UCI_Elo value 250..3000`
(plays like the GUI bots of that rating), `position [startpos | fen ...] [moves ...]`,
`go [wtime btime winc binc movestogo depth nodes movetime infinite]`, `stop`, `quit`.
Extra commands: `d` (print board), `eval`, `moves`, `perft N`, `bench [depth]`.

Example:

```bash
printf 'position startpos moves e2e4\ngo movetime 1000\n' | ./build/chess-uci
```

## Tests

```bash
ctest --test-dir build --output-on-failure
```

## Project layout

```
engine/   types, bitboards & magics, zobrist, position (FEN, make/unmake, SAN,
          draw rules, SEE), move generation, evaluation, transposition table,
          search (MultiPV), perft, PGN, openings (named opening table / book),
          bot (bot roster, skill model, personalities, chat), review (game review),
          rating (Elo for the player's rating)
uci/      UCI protocol front-end
gui/      Qt GUI: main window, board widget, engine & review threads, bot selection
          dialog, player panels / eval bar / eval graph widgets, promotion dialog
tests/    test suite
```

## License

See [LICENSE](LICENSE).
