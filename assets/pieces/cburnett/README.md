# Piece artwork and attribution

This theme is distributed with the GUI for offline use. The original SVGs are
in `source/`; the 256×256 transparent PNGs are rasterized copies. No network
access is needed to use them. `tools/build_piece_assets.py` in the source tree
reproduces the PNGs with resvg-py and Pillow. Rasterization and centering are
changes to the original artworks.

* **Cburnett standard pieces**, `source/standard/` and `standard/`: Colin M. L.
  Burnett, [Lichess Cburnett set](https://github.com/lichess-org/lila/tree/99d2caa7d0f9e6d132cb07c3501d543ec3801eac/public/piece/cburnett).
  Lichess [credits](https://github.com/lichess-org/lila/blob/99d2caa7d0f9e6d132cb07c3501d543ec3801eac/COPYING.md)
  identify the license as GPL-2.0-or-later. The license is in
  `licenses/GPL-2.0-or-later.txt`.
* **Fairy compounds**, `fairy/`: new compositions of the Cburnett bishop,
  rook, or queen with a knight emblem. These are modified Cburnett artwork,
  distributed under GPL-2.0-or-later. The generation script is the editable
  source for these compositions; they are not claimed to be original Lichess
  or PyChess fairy designs.
* **Shogi pieces**, `source/shogi/` and `shogi/`: Hari Seldon, modified by
  orangain, [shogi-piece-images](https://github.com/orangain/shogi-piece-images/tree/6db8fccd3cbf5e4782f5d11e70f4dc6f6a532165/dist).
  Licensed under [CC BY-SA 3.0 Unported](https://creativecommons.org/licenses/by-sa/3.0/),
  included in `licenses/CC-BY-SA-3.0.txt`. Each SVG identifies its original
  Wikimedia artwork. The PNGs are resized and rasterized derivatives.
* **Xiangqi pieces**, `source/xiangqi/` and `xiangqi/`: Jasmin Scharrer and
  Sebastian Pipping, [PyChess Variants euro set](https://github.com/pychess/pychess-variants/tree/aa28a2c5c6dc22d82392c99916e33f33d8d9b26b/static/images/pieces/xiangqi/euro).
  Licensed under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/),
  included in `licenses/CC-BY-4.0.txt`. The PNGs are resized and rasterized
  derivatives. Upstream license details: [LICENSE.json](https://github.com/pychess/pychess-variants/blob/aa28a2c5c6dc22d82392c99916e33f33d8d9b26b/static/images/pieces/xiangqi/euro/LICENSE.json).

All license notices apply to the respective assets, not automatically to the
entire GUI or other artwork. Artwork is provided without warranty.
