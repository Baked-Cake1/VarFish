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

The GUI launches one engine with `CREATE_NO_WINDOW`, and reads both output
pipes independently. Writes and process setup run off the window thread. The
engine controls its own output buffering: the bundled engine flushes UCI
responses, but a third-party engine must also flush complete lines. The GUI
loads a neighboring `variants.ini` *before* `uci` so the advertised variant
list includes it. Consequently a slow variant load delays `uciok`; the engine
also initializes its tables, threads, and default NNUE before entering its UCI
loop. The GUI sets a discovered NNUE file before `isready`, so the second
interval includes that option's processing. No recursive directory scan or
engine respawn is performed (only a few fixed executable locations and one
`nn-*.nnue` lookup beside the engine).

For Windows verification, run the GUI and confirm that the console displays
`load variants.ini` (when present), `uci`, `uciok`, `isready`, and `readyok` in
order, with timings and a responsive window. A test UCI executable that delays
`uciok` or `readyok` for over ten seconds and writes to stderr can be selected
through the engine picker to check each warning and recovery. Also check that
hiding/showing and clearing the console do not interrupt a running game.
