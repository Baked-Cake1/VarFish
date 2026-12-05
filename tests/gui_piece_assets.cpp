#include "../gui/PieceAssets.h"
#include <cassert>
#include <iostream>
#include <fstream>
int main() {
    assert(pieceAsset(L"chess", L'K', true, false, false).path == L"standard/wK.png");
    assert(pieceAsset(L"capablanca", L'A', true, false, false).path == L"fairy/wArchbishop.png");
    assert(pieceAsset(L"amazon", L'a', false, false, false).path == L"fairy/bAmazon.png");
    assert(pieceAsset(L"janus", L'J', true, false, false).path == L"fairy/wArchbishop.png");
    assert(pieceAsset(L"perfect", L'C', false, false, false).path == L"fairy/bChancellor.png");
    assert(pieceAsset(L"centaur", L'C', true, false, false).path.empty());
    assert(pieceAsset(L"shogi", L'P', true, true, false).path == L"shogi/0TO.png");
    assert(pieceAsset(L"shogi", L'P', true, true, false).showsPromotion);
    assert(pieceAsset(L"shogi", L'B', false, true, false).path == L"shogi/1UM.png");
    assert(pieceAsset(L"shogi", L'B', false, true, true).path == L"shogi/0UM.png");
    assert(pieceAsset(L"xiangqi", L'A', true, false, false).path == L"xiangqi/red_advisor.png");
    assert(pieceAsset(L"xiangqi", L'C', false, false, false).path == L"xiangqi/black_cannon.png");
    assert(pieceAsset(L"custom", L'Z', true, false, false).path.empty());
    const wchar_t* variants[] = {L"chess", L"amazon", L"georgian", L"gustav3", L"perfect", L"fairy",
        L"capablanca", L"capahouse", L"caparandom", L"gothic", L"embassy", L"grand", L"opulent",
        L"tencubed", L"janus", L"modern", L"seirawan", L"shouse", L"dragon", L"almost", L"sortofalmost",
        L"chigorin", L"chancellor", L"shogi", L"minishogi", L"xiangqi", L"manchu"};
    for (auto variant : variants) for (wchar_t ch = L'A'; ch <= L'Z'; ++ch)
        for (bool white : {false, true}) for (bool promoted : {false, true}) for (bool flipped : {false, true}) {
            auto asset = pieceAsset(variant, ch, white, promoted, flipped);
            if (asset.path.empty()) continue;
            std::string relative(asset.path.begin(), asset.path.end());
            std::ifstream f("assets/pieces/cburnett/" + relative, std::ios::binary);
            assert(f.good());
        }
    std::cout << "GUI piece mapping and referenced files passed\n";
}
