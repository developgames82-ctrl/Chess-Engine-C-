# Qt Chess — C++ chess engine with a Qt GUI

A complete chess program written in C++17:

- **`chesscore`** – a chess engine library with no GUI dependencies
- **`chess-gui`** – a Qt Widgets desktop application (Qt 6 or Qt 5.15)
- **`chess-uci`** – the same engine as a UCI command-line engine, usable in Arena, CuteChess, BanksiaGUI, etc.
- **`chess-tests`** – a self-contained test suite (perft, rules, notation, search, PGN)

![Board](docs/screenshot.png)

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
- Iterative deepening, aspiration windows, principal variation search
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

### GUI
- Board with drag-and-drop **and** click-to-move, legal move markers,
  last-move and check highlighting, coordinates, board flipping
- Promotion piece picker
- Play as White or Black against the engine, human vs human, or engine vs engine
- 8 engine levels (from a beginner that sometimes blunders up to 10 s per move)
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

Keyboard shortcuts: `Ctrl+N` new game, `Ctrl+Z` take back, `Ctrl+Y`/`Ctrl+Shift+Z`
forward, `Home`/`End` first/last position, `Ctrl+M` engine move now, `Ctrl+H`
hint, `Ctrl+A` analysis, `Ctrl+F` flip board, `Ctrl+S` save PGN, `Ctrl+O` open PGN.

### UCI engine

```bash
./build/chess-uci
```

Supported commands: `uci`, `isready`, `ucinewgame`, `setoption name Hash value N`,
`setoption name Clear Hash`, `position [startpos | fen ...] [moves ...]`,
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
          search, perft, PGN
uci/      UCI protocol front-end
gui/      Qt GUI: main window, board widget, engine thread, promotion dialog
tests/    test suite
```

## License

See [LICENSE](LICENSE).
