# Fairy-Stockfish GUI (Windows)

This repository includes a native Win32 front end for the Fairy-Stockfish UCI engine. It does not require a separate GUI framework or runtime. Its dark, custom-drawn interface uses themed controls, a move-history panel, an evaluation bar, and a high-contrast variant board. Classical Chess is always offered as the first built-in variant, with a friendly label mapped to Fairy-Stockfish's `chess` identifier. It supports the engine's configured variants and board dimensions, legal-move highlights, drops, promotions, move entry, undo, board flipping, engine-vs-human play, two-player play, and analysis mode.

## Build

From the repository root on Windows, run:

```bat
build-windows.cmd
```

The script searches for a Visual Studio C++ x64 toolchain. If none is installed, it downloads the official Visual Studio Build Tools bootstrapper from Microsoft and installs the C++ tools and Windows SDK (internet access and installer approval are required). With no previous executables it builds both the large-board Fairy-Stockfish engine and the GUI into `build\windows\`. If either executable is already present, it asks whether to rebuild the GUI, the engine, both, or cancel. Rebuilds link to a temporary executable first; if the previous GUI or engine is still running and Windows will not replace it, the script asks you to close the application and retries. It also places `variants.ini` beside the executables.

Launch `build\windows\Fairy-Stockfish-GUI.exe`; it starts the adjacent `fairy-stockfish-largeboards.exe`. If the engine is elsewhere, the GUI offers a file picker. The GUI also offers **Load variants...** for an additional variant configuration file.

To test the engine interactively, open Command Prompt or the Visual Studio Developer Command Prompt, run `cd /d path\to\build\windows`, then run `fairy-stockfish-largeboards.exe`. Type `uci` and press Enter; the engine should respond with its UCI options and `uciok`. The engine is explicitly linked as a console application so it accepts keyboard input when run directly.

The GUI communicates with the engine over its standard UCI input/output pipes. Source: `FairyStockfishGui.cpp`.

## Engine console and startup

The **Console** button shows or hides the docked log; **Clear** clears its
visible contents. The panel follows new output automatically and retains up to
roughly one million characters. It shows the resolved executable, launch PID
or Windows error, commands, and separate stdout/stderr lines. Times in brackets
are local display times; the spawn-to-`uciok` and `uciok`-to-`readyok` intervals
use a monotonic high-resolution clock. If either response takes more than ten
seconds, the log warns and repeats the most recent 200 stderr lines. This is a
warning, not a cancellation: a slow engine can still finish starting. Clear
only clears the display, not the stderr history used in a warning.

The GUI launches one engine with `CREATE_NO_WINDOW` and sets its working
directory to the engine folder. It reads stdout and stderr continuously on
separate threads. Process setup and writes also run off the window thread. The
child inherits its pipe ends as standard handles; the parent closes its
copies of those ends and keeps the stdin write handle open. Each command is
written as raw bytes with a CRLF terminator and no BOM. A completed `WriteFile`
needs no userspace flush; calling `FlushFileBuffers` on the pipe would instead
wait for the child to read and could block. The console logs successful write
byte counts and escaped bytes, each read's byte count, and escaped raw lines
(including their original terminators). A partial final line is logged at EOF.
The engine controls its own output buffering: the bundled engine flushes UCI
responses, but a third-party engine must also flush complete lines.

If `uciok` has not arrived after two seconds, the GUI queues one diagnostic
`uci` retry. It cancels a queued retry if the response arrives first and ignores
the extra `uciok` if both commands were consumed. A successful pipe write only
proves Windows accepted the bytes, not that the engine has read them; the retry
cannot fix an engine still busy or stuck in its pre-UCI initialization.

The first command is `uci`. After `uciok`, the GUI sets `VariantPath` to an
adjacent `variants.ini` and `EvalFile` to a discovered adjacent NNUE file,
when present, using absolute paths, then sends `isready`. The engine initializes
its tables, threads, and default NNUE before entering its UCI loop, so a slow
`uciok` can still reflect initialization before it reads any commands. In
particular, the Windows build now enables precomputed large-board magics, as
the normal large-board Makefile does, instead of searching for them at startup.
Rebuild the **engine**, not just the GUI, to use this change. Loading
these optional files is reflected in the `uciok`-to-`readyok` interval. The
GUI requests `uci` once more *after* `readyok` when a variants file was loaded,
to refresh the variant list, since `VariantPath` does not print updated options.
The engine is not respawned. There is no recursive scan: only a few fixed
executable locations and one `nn-*.nnue` lookup beside the engine. The engine
uses narrow Windows paths; the GUI prefers short path aliases and otherwise the
system ANSI code page. If a path cannot be represented, it is skipped with a
console warning instead of being silently corrupted.

For Windows verification, run the GUI and confirm that the console displays
`uci`, `uciok`, optional `setoption name VariantPath value ...` and
`setoption name EvalFile value ...`, `isready`, and `readyok`, in that order.
When a variants file is present, check that the subsequent `uci`/`uciok` refresh
populates its custom variants. Also test with neither file present and with
paths containing spaces. A test UCI executable that delays `uciok` or `readyok`
for over ten seconds and writes to stderr can be selected through the engine
picker to check each warning and recovery. Test a delay longer than two seconds
but shorter than ten too: the log should show one retry, and two `uciok` lines
must not issue duplicate options or start extra games. With a fast engine, no
retry should be sent. Check that hiding/showing and clearing the console do not
interrupt a running game.

## Board animation and input

Use **Animation Speed** in the menu to choose Off, Fast (100 ms), Normal
(160 ms, the default), or Smooth (240 ms). Changes apply to new animations;
Off also immediately snaps any animation in progress to the current position.
The setting lasts for the current session. Click-to-move still works, or drag a
piece from its square to a legal destination. An illegal or cancelled drag
returns to its origin; promotion choices still use the move menu.

Moves are animated from the last authoritative engine position to the next
one, including captures, en passant, castling, drops, and promotions. A new
position, undo, or new game supersedes an active animation. Last-move, legal
move and check indicators fade in, then remain visible without an idle animation
loop. The GUI uses a reusable GDI offscreen backbuffer and an elapsed-time
16 ms timer only during transitions, requesting a finer Windows timer resolution
only while active. This targets smooth 60 Hz updates; actual frame rate and
presentation depend on Windows scheduling, display composition and hardware.
The existing pipe readers and writer remain separate from the UI thread, and
console updates are batched to reduce interference from verbose engine output.

The platform-independent transition tests can be run without a Windows engine:

```sh
c++ -std=c++17 -O0 tests/gui_animation.cpp -o /tmp/gui_animation_test
/tmp/gui_animation_test
```

On Windows, also test both board orientations and a large board, promotion,
castling, en passant, pocket drops, illegal drags, switching speed to Off during
a move, undo/new game during a transition, and rapid engine moves. Check that
the animation snaps to the newest engine position and that the GUI remains
responsive with the console open during analysis. These visual and frame-rate
checks require Windows and a real display; cross-compilation alone cannot verify
them.

## Offline piece artwork

The GUI uses the bundled Cburnett chess artwork, Cburnett-derived Amazon,
Archbishop/Janus and Chancellor compounds, Shogi pieces, and Xiangqi pieces.
`build-windows.cmd` copies `assets\pieces\cburnett` next to the GUI under
`build\windows\assets\pieces\cburnett`; keep that directory with the GUI
when moving or distributing it. No artwork is downloaded at runtime. The theme's
`README.md` and `licenses` directory contain attribution and license terms.

GDI+ decodes the transparent PNGs and caches high-quality prescaled bitmaps for
the current square size and animation scale levels. The cache is recreated on
resize, variant change or board flip. The GUI uses a labeled badge if an image
is missing or a piece has no known artwork, rather than trying to guess the
meaning of an unknown fairy letter. FEN letters are mapped per known built-in
variant family; for user-defined variants the engine does not supply enough
piece-identity metadata for the GUI to infer every custom meaning. Standard
chess letters use Cburnett by default. Shogi faces rotate with the board, and
promoted Shogi art is selected where available. Crazyhouse-style promotion
markers remain visible. The theme directory is isolated for future themes; the
current GUI does not yet offer a piece-set selector.

To check the portable mappings and the packaged PNG inventory on Linux:

```sh
c++ -std=c++17 -O0 tests/gui_piece_assets.cpp -o /tmp/gui_piece_assets
/tmp/gui_piece_assets
python3 tests/check_piece_assets.py
```

On Windows, build the GUI and check both colors at multiple window sizes and
DPI settings. Test a Capablanca/Janus compound, a promoted Shogi piece, board
flipping, Xiangqi and a custom unknown piece, as well as move/drag animations.
Temporarily remove one PNG to check the labeled fallback and console warning,
then restore it. Visual output and Windows packaging still need a Windows run.
