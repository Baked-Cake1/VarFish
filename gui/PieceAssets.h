// Piece-art mapping for the built-in variant families; paths are relative to
// assets/pieces/<theme>. Unknown/custom symbols deliberately use a badge.
// This file is part of Fairy-Stockfish and licensed under the GNU GPL v3.
#ifndef FAIRY_GUI_PIECE_ASSETS_H
#define FAIRY_GUI_PIECE_ASSETS_H
#include <cwctype>
#include <initializer_list>
#include <string>

inline bool pieceVariantIs(const std::wstring& name, std::initializer_list<const wchar_t*> choices) {
    for (const auto* choice : choices) if (name == choice) return true;
    return false;
}

struct PieceAsset {
    std::wstring path;
    bool showsPromotion = false;
};

inline PieceAsset pieceAsset(const std::wstring& variant, wchar_t symbol,
                             bool white, bool promoted, bool flipped) {
    wchar_t ch = std::towupper(symbol);
    if (pieceVariantIs(variant, {L"shogi", L"checkshogi", L"shoshogi", L"minishogi", L"mini",
                                 L"kyotoshogi", L"micro", L"gorogoro", L"judkins"})) {
        const wchar_t* code = nullptr;
        bool hasPromotion = false;
        switch (ch) {
            case L'P': code = promoted ? L"TO" : L"FU"; hasPromotion = promoted; break;
            case L'L': code = promoted ? L"NY" : L"KY"; hasPromotion = promoted; break;
            case L'N': code = promoted ? L"NK" : L"KE"; hasPromotion = promoted; break;
            case L'S': code = promoted ? L"NG" : L"GI"; hasPromotion = promoted; break;
            case L'G': code = L"KI"; break;
            case L'B': code = promoted ? L"UM" : L"KA"; hasPromotion = promoted; break;
            case L'R': code = promoted ? L"RY" : L"HI"; hasPromotion = promoted; break;
            case L'K': code = white ? L"OU" : L"GY"; break;
        }
        if (!code) return {};
        // The upstream 0/1 images face opposite sides; flipping the board
        // flips the pieces as well, regardless of who is to move.
        return {std::wstring(L"shogi/") + ((white != flipped) ? L"0" : L"1") + code + L".png", hasPromotion};
    }
    if (pieceVariantIs(variant, {L"xiangqi", L"minixiangqi", L"manchu", L"supply"})) {
        const wchar_t* code = nullptr;
        switch (ch) {
            case L'P': code = L"pawn"; break;
            case L'N': code = L"horse"; break;
            case L'B': code = L"elephant"; break;
            case L'R': code = L"chariot"; break;
            case L'A': code = L"advisor"; break;
            case L'C': code = L"cannon"; break;
            case L'K': code = L"king"; break;
        }
        if (!code) return {};
        return {std::wstring(L"xiangqi/") + (white ? L"red_" : L"black_") + code + L".png", false};
    }
    const wchar_t* fairy = nullptr;
    if ((ch == L'A' && pieceVariantIs(variant, {L"amazon", L"georgian", L"gustav3"})) ||
        (ch == L'G' && variant == L"perfect")) fairy = L"Amazon";
    else if ((ch == L'A' && pieceVariantIs(variant, {L"fairy", L"capablanca", L"capahouse", L"caparandom",
                                                     L"gothic", L"embassy", L"grand", L"opulent", L"tencubed"})) ||
             (ch == L'J' && variant == L"janus") ||
             (ch == L'M' && pieceVariantIs(variant, {L"modern", L"perfect"})) ||
             (ch == L'H' && pieceVariantIs(variant, {L"seirawan", L"shouse"})) ||
             (ch == L'D' && variant == L"dragon")) fairy = L"Archbishop";
    else if ((ch == L'C' && pieceVariantIs(variant, {L"fairy", L"almost", L"sortofalmost", L"chigorin", L"perfect",
                                                     L"capablanca", L"capahouse", L"caparandom", L"gothic", L"embassy",
                                                     L"chancellor", L"grand", L"opulent"})) ||
             (ch == L'M' && variant == L"tencubed") ||
             (ch == L'E' && pieceVariantIs(variant, {L"seirawan", L"shouse"}))) fairy = L"Chancellor";
    if (fairy) return {std::wstring(L"fairy/") + (white ? L"w" : L"b") + fairy + L".png", false};
    if (ch == L'P' || ch == L'N' || ch == L'B' || ch == L'R' || ch == L'Q' || ch == L'K')
        return {std::wstring(L"standard/") + (white ? L"w" : L"b") + ch + L".png", false};
    return {};
}
#endif
