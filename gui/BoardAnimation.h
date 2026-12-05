// Pure board-transition helpers shared by the Win32 GUI and its tests.
// This file is part of Fairy-Stockfish and licensed under the GNU GPL v3.
#ifndef FAIRY_GUI_BOARD_ANIMATION_H
#define FAIRY_GUI_BOARD_ANIMATION_H

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cwctype>
#include <string>
#include <vector>

struct Cell {
    bool empty = true;
    bool wall = false;
    bool white = false;
    bool promoted = false;
    wchar_t ch = 0;
};

struct CapturedSprite { Cell cell; int file, rank; };
struct BoardAnimation {
    bool active = false, drop = false, promotion = false, returning = false, dragged = false;
    Cell piece, result;
    int fromFile = 0, fromRank = 0, toFile = 0, toRank = 0;
    double startX = 0, startY = 0, elapsed = 0, duration = 0;
    std::vector<CapturedSprite> captures;
    bool rookMoves = false;
    Cell rook;
    int rookFromFile = 0, rookFromRank = 0, rookToFile = 0, rookToRank = 0;
};

inline double easeOut(double t) {
    t = std::max(0.0, std::min(1.0, t));
    double n = 1.0 - t;
    return 1.0 - n * n * n;
}

inline bool animationSquare(const std::string& move, size_t& pos, int files, int ranks,
                            int& file, int& rank) {
    if (pos >= move.size() || move[pos] < 'a' || move[pos] > 'z') return false;
    file = move[pos++] - 'a';
    if (pos >= move.size() || !std::isdigit(static_cast<unsigned char>(move[pos]))) return false;
    rank = 0;
    while (pos < move.size() && std::isdigit(static_cast<unsigned char>(move[pos]))) {
        // Avoid overflow for malformed engine output.
        if (rank > ranks) return false;
        rank = rank * 10 + (move[pos++] - '0');
    }
    --rank;
    return file >= 0 && file < files && rank >= 0 && rank < ranks;
}

inline BoardAnimation makeMoveAnimation(const std::vector<std::vector<Cell>>& before,
                                        const std::vector<std::vector<Cell>>& after,
                                        const std::string& move, bool dragged, int durationMs) {
    BoardAnimation anim;
    if (durationMs <= 0 || before.empty() || before.size() != after.size() || after[0].empty()) return anim;
    int ranks = static_cast<int>(after.size());
    int files = static_cast<int>(after[0].size());
    for (int r = 0; r < ranks; ++r)
        if (before[r].size() != static_cast<size_t>(files) || after[r].size() != static_cast<size_t>(files))
            return anim;
    size_t at = move.find('@'), pos = at == std::string::npos ? 0 : at + 1;
    int fx = 0, fy = 0, tx, ty;
    if (at == std::string::npos && !animationSquare(move, pos, files, ranks, fx, fy)) return anim;
    if (!animationSquare(move, pos, files, ranks, tx, ty)) return anim;
    Cell oldPiece = at == std::string::npos ? before[fy][fx] : after[ty][tx];
    if (oldPiece.empty || oldPiece.wall) return anim;
    bool king = at == std::string::npos && std::towupper(oldPiece.ch) == L'K';
    bool castle = king && !before[ty][tx].empty && before[ty][tx].white == oldPiece.white &&
                  std::towupper(before[ty][tx].ch) == L'R';
    if (castle) {
        // Chess960 encodes castling as king-to-rook, even if the king stays put.
        if (!after[fy][fx].empty && after[fy][fx].white == oldPiece.white &&
            std::towupper(after[fy][fx].ch) == L'K') { tx = fx; ty = fy; }
        else for (int r = 0; r < ranks; ++r)
            for (int f = 0; f < files; ++f)
                if (!after[r][f].empty && after[r][f].white == oldPiece.white &&
                    std::towupper(after[r][f].ch) == L'K' &&
                    (before[r][f].empty || std::towupper(before[r][f].ch) != L'K')) { tx = f; ty = r; }
    }
    Cell result = after[ty][tx];
    if (result.empty || result.wall || result.white != oldPiece.white) return anim;
    anim.active = true;
    anim.drop = at != std::string::npos;
    anim.dragged = dragged;
    anim.piece = oldPiece;
    anim.result = result;
    anim.promotion = oldPiece.ch != result.ch || oldPiece.promoted != result.promoted;
    anim.fromFile = fx; anim.fromRank = fy; anim.toFile = tx; anim.toRank = ty;
    anim.duration = durationMs / 1000.0 * (anim.drop ? 0.75 : 1.0);
    for (int r = 0; r < ranks; ++r)
        for (int f = 0; f < files; ++f) {
            const Cell& old = before[r][f];
            const Cell& now = after[r][f];
            if (!old.empty && !old.wall && old.white != oldPiece.white &&
                (now.empty || now.white != old.white)) anim.captures.push_back({old, f, r});
        }
    // Detect the accompanying rook for standard and Chess960 castling.
    if (king) {
        int rookFrom = -1, rookTo = -1;
        for (int r = 0; r < ranks; ++r)
            for (int f = 0; f < files; ++f) {
                const Cell& old = before[r][f]; const Cell& now = after[r][f];
                bool oldRook = !old.empty && !old.wall && old.white == oldPiece.white && std::towupper(old.ch) == L'R';
                bool newRook = !now.empty && !now.wall && now.white == oldPiece.white && std::towupper(now.ch) == L'R';
                if (oldRook && !newRook) rookFrom = r * files + f;
                if (newRook && !oldRook) rookTo = r * files + f;
            }
        if (rookFrom >= 0 && rookTo >= 0) {
            anim.rookMoves = true;
            anim.rookFromFile = rookFrom % files; anim.rookFromRank = rookFrom / files;
            anim.rookToFile = rookTo % files; anim.rookToRank = rookTo / files;
            anim.rook = before[anim.rookFromRank][anim.rookFromFile];
        }
    }
    return anim;
}
#endif
