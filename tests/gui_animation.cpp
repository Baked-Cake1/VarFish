// Portable regression tests for the GUI's authoritative board transitions.
#include "../gui/BoardAnimation.h"
#include <cassert>
#include <cmath>
#include <iostream>

using Board = std::vector<std::vector<Cell>>;
Cell piece(wchar_t ch, bool white, bool promoted = false) {
    Cell c; c.empty = false; c.white = white; c.ch = ch; c.promoted = promoted; return c;
}
Board board(int files = 8, int ranks = 8) { return Board(ranks, std::vector<Cell>(files)); }

int main() {
    assert(easeOut(-1) == 0 && easeOut(0) == 0 && easeOut(1) == 1 && easeOut(2) == 1);
    assert(std::abs(easeOut(0.5) - 0.875) < 1e-12);
    Board before = board(), after = before;
    before[1][4] = piece(L'P', true);
    after[3][4] = before[1][4];
    auto a = makeMoveAnimation(before, after, "e2e4", false, 160);
    assert(a.active && !a.drop && !a.promotion && a.fromFile == 4 && a.fromRank == 1 &&
           a.toFile == 4 && a.toRank == 3 && a.captures.empty() && a.duration == 0.16);
    assert(!makeMoveAnimation(before, after, "e2e4", false, 0).active);
    assert(!makeMoveAnimation(before, after, "e2a999999999999999999999999", false, 160).active);
    assert(!makeMoveAnimation(before, board(10, 8), "e2e4", false, 160).active);

    before = board(); after = before;
    before[4][4] = piece(L'P', true); before[4][3] = piece(L'p', false);
    after[5][3] = before[4][4]; // En passant: victim is not on destination.
    a = makeMoveAnimation(before, after, "e5d6", false, 160);
    assert(a.active && a.captures.size() == 1 && a.captures[0].file == 3 && a.captures[0].rank == 4);

    before = board(); after = before;
    before[6][0] = piece(L'P', true); before[7][1] = piece(L'r', false);
    after[7][1] = piece(L'Q', true, true);
    a = makeMoveAnimation(before, after, "a7b8q", true, 240);
    assert(a.active && a.dragged && a.promotion && a.captures.size() == 1);
    before = board(); after = before; after[3][4] = piece(L'N', true);
    a = makeMoveAnimation(before, after, "N@e4", false, 160);
    assert(a.active && a.drop && std::abs(a.duration - 0.12) < 1e-9);

    before = board(); after = before;
    before[0][4] = piece(L'K', true); before[0][7] = piece(L'R', true);
    after[0][6] = piece(L'K', true); after[0][5] = piece(L'R', true);
    a = makeMoveAnimation(before, after, "e1g1", false, 160);
    assert(a.active && a.rookMoves && a.rookFromFile == 7 && a.rookToFile == 5);
    a = makeMoveAnimation(before, after, "e1h1", false, 160);
    assert(a.active && a.toFile == 6 && a.rookMoves);
    before = board(); after = before;
    before[0][6] = piece(L'K', true); before[0][7] = piece(L'R', true);
    after[0][6] = piece(L'K', true); after[0][5] = piece(L'R', true);
    a = makeMoveAnimation(before, after, "g1h1", false, 160);
    assert(a.active && a.toFile == 6 && a.rookMoves);
    before = board(12, 10); after = before;
    before[8][11] = piece(L'R', true); after[9][11] = before[8][11];
    a = makeMoveAnimation(before, after, "l9l10", false, 100);
    assert(a.active && a.fromRank == 8 && a.toRank == 9);
    std::cout << "GUI animation transitions passed\n";
}
