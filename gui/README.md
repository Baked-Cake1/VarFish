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
