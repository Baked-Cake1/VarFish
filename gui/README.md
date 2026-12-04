# Fairy-Stockfish GUI (Windows)

This repository includes a native Win32 front end for the Fairy-Stockfish UCI engine. It does not require a separate GUI framework or runtime. Its dark, custom-drawn interface uses themed controls, a move-history panel, and a high-contrast variant board. It supports the engine's configured variants and board dimensions, legal-move highlights, drops, promotions, move entry, undo, board flipping, engine-vs-human play, two-player play, and analysis mode.

## Build

From the repository root on Windows, run:

```bat
build-windows.cmd
```

The script searches for a Visual Studio C++ x64 toolchain. If none is installed, it downloads the official Visual Studio Build Tools bootstrapper from Microsoft and installs the C++ tools and Windows SDK (internet access and installer approval are required). It builds both the large-board Fairy-Stockfish engine and the GUI into `build\windows\`, then places `variants.ini` beside them.

Launch `build\windows\Fairy-Stockfish-GUI.exe`; it starts the adjacent `fairy-stockfish-largeboards.exe`. If the engine is elsewhere, the GUI offers a file picker. The GUI also offers **Load variants...** for an additional variant configuration file.

The GUI communicates with the engine over its standard UCI input/output pipes. Source: `FairyStockfishGui.cpp`.
