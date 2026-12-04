// Fairy-Stockfish GUI
//
// A small, dependency-free Win32 graphical user interface for the
// Fairy-Stockfish engine. The GUI talks to the engine through the UCI
// protocol, so it supports all variants, board sizes, drops, promotions,
// gating, etc. that the engine supports.
//
// Build with build-windows.cmd (MSVC) or manually, e.g.:
//   cl /std:c++17 /O2 /EHsc /utf-8 /DUNICODE /D_UNICODE \
//      gui\FairyStockfishGui.cpp /Fe:Fairy-Stockfish-GUI.exe \
//      /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib comctl32.lib comdlg32.lib
//
// This file is part of Fairy-Stockfish and licensed under the GNU GPL v3.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cwctype>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")

namespace {

// ---------------------------------------------------------------------------
// Control identifiers
// ---------------------------------------------------------------------------
enum {
    IDC_VARIANT = 1001,
    IDC_MODE,
    IDC_NEW,
    IDC_UNDO,
    IDC_FLIP,
    IDC_ENGINE_MOVE,
    IDC_MOVE_EDIT,
    IDC_MOVE_PLAY,
    IDC_TIME_EDIT,
    IDC_LOAD_VARIANTS,
    IDC_MOVE_LIST,
    IDC_STATUS,
    IDC_HAND_BASE = 2000
};

const UINT WM_APP_ENGINE_LINE = WM_APP + 1;
const UINT WM_APP_ENGINE_EXIT = WM_APP + 2;

struct Cell {
    bool empty = true;
    bool wall = false;
    bool white = false;
    bool promoted = false;
    wchar_t ch = 0;
};

HINSTANCE g_inst = nullptr;
HWND g_hwnd = nullptr;
HWND g_variant = nullptr;
HWND g_mode = nullptr;
HWND g_moveList = nullptr;
HWND g_status = nullptr;
HWND g_moveEdit = nullptr;
HWND g_timeEdit = nullptr;
HWND g_variantLabel = nullptr;
HWND g_modeLabel = nullptr;
HWND g_moveLabel = nullptr;
HWND g_timeLabel = nullptr;

HANDLE g_engineProcess = nullptr;
HANDLE g_engineIn = nullptr;   // write end of the engine's stdin
HANDLE g_engineOut = nullptr;  // read end of the engine's stdout
HANDLE g_readerThread = nullptr;
std::wstring g_engineDir;
std::wstring g_evalFile;

bool g_started = false;
bool g_reloading = false;
bool g_engineReady = false;
bool g_engineThinking = false;
bool g_awaitingPerft = false;
bool g_gameOver = false;
bool g_pendingNewGame = false;
bool g_pendingUndo = false;
bool g_ignoreBestmove = false;
bool g_shuttingDown = false;

std::wstring g_variantName = L"chess";
std::vector<std::string> g_variantList;
std::string g_variantDefault = "chess";

std::vector<std::string> g_moves;
std::vector<std::string> g_legalMoves;
std::vector<std::wstring> g_checkers;

int g_files = 8;
int g_ranks = 8;
std::vector<std::vector<Cell>> g_board;  // [rank][file], rank 0 is rank 1
bool g_whiteToMove = true;
std::wstring g_holdings;

int g_selected = -1;          // square index (rank * g_files + file)
std::wstring g_dropPiece;     // selected hand piece for a drop
std::wstring g_lastFrom;
std::wstring g_lastTo;
bool g_flipped = false;

RECT g_boardRect = {0, 0, 0, 0};
RECT g_handRect = {0, 0, 0, 0};
int g_square = 64;

HFONT g_uiFont = nullptr;
HFONT g_pieceFont = nullptr;
HFONT g_letterFont = nullptr;
HFONT g_coordFont = nullptr;
int g_pieceFontSize = 0;

std::vector<HWND> g_handButtons;
std::vector<wchar_t> g_handButtonChars;
std::vector<std::string> g_popupMoves;

// ---------------------------------------------------------------------------
// Small string helpers (FEN/UCI are ASCII, so a simple widening is enough)
// ---------------------------------------------------------------------------
std::wstring widen(const std::string& s) {
    std::wstring w;
    w.reserve(s.size());
    for (unsigned char c : s)
        w.push_back(static_cast<wchar_t>(c));
    return w;
}

std::string narrow(const std::wstring& w) {
    std::string s;
    s.reserve(w.size());
    for (wchar_t c : w)
        s.push_back(c < 128 ? static_cast<char>(c) : '?');
    return s;
}

std::string narrowPath(const std::wstring& path) {
    // The engine's Windows file APIs consume narrow paths. Prefer the legacy
    // 8.3 alias so paths under non-ASCII Windows user names remain usable.
    DWORD needed = GetShortPathNameW(path.c_str(), nullptr, 0);
    if (needed > 0) {
        std::vector<wchar_t> shortPath(needed);
        DWORD written = GetShortPathNameW(path.c_str(), shortPath.data(), needed);
        if (written > 0 && written < needed)
            return narrow(std::wstring(shortPath.data(), written));
    }
    return narrow(path);
}

std::string trim(const std::string& s) {
    size_t b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos)
        return "";
    size_t e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

std::string squareName(int file, int rank) {
    std::string s;
    s.push_back(static_cast<char>('a' + file));
    s += std::to_string(rank + 1);
    return s;
}

// Parses a square such as "e4" or "a10" starting at pos.
bool parseSquareToken(const std::string& s, size_t& pos, std::string& out) {
    if (pos >= s.size() || s[pos] < 'a' || s[pos] > 'z')
        return false;
    size_t start = pos++;
    if (pos >= s.size() || !std::isdigit(static_cast<unsigned char>(s[pos])))
        return false;
    while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos])))
        ++pos;
    out = s.substr(start, pos - start);
    return true;
}

bool fileExists(const std::wstring& path) {
    DWORD attr = GetFileAttributesW(path.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

std::wstring moduleDirectory() {
    wchar_t path[MAX_PATH] = {0};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring p(path);
    size_t slash = p.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L"." : p.substr(0, slash);
}

std::wstring findNetIn(const std::wstring& dir) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\nn-*.nnue").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE)
        return L"";
    std::wstring name = fd.cFileName;
    FindClose(h);
    return name;
}

std::wstring findEngine() {
    std::wstring dir = moduleDirectory();
    const wchar_t* names[] = {
        L"fairy-stockfish.exe",
        L"fairy-stockfish-largeboards.exe",
        L"fairy-stockfish-largeboard_x86-64.exe",
        L"stockfish.exe"
    };
    std::vector<std::wstring> dirs = {dir, dir + L"\\bin", dir + L"\\..\\bin", dir + L"\\.."};
    for (const auto& d : dirs)
        for (const wchar_t* n : names)
            if (fileExists(d + L"\\" + n))
                return d + L"\\" + n;

    int answer = MessageBoxW(
        nullptr,
        L"The Fairy-Stockfish engine executable was not found next to this GUI.\n\n"
        L"Would you like to locate it manually?",
        L"Fairy-Stockfish GUI",
        MB_YESNO | MB_ICONQUESTION);
    if (answer != IDYES)
        return L"";

    wchar_t file[MAX_PATH] = {0};
    OPENFILENAMEW ofn = {0};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hwnd;
    ofn.lpstrFilter = L"Engine executable (*.exe)\0*.exe\0All files (*.*)\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = L"Locate the Fairy-Stockfish engine";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameW(&ofn))
        return file;
    return L"";
}

// ---------------------------------------------------------------------------
// Engine process handling
// ---------------------------------------------------------------------------
void sendEngine(const std::string& command) {
    if (!g_engineIn)
        return;
    std::string data = command + "\n";
    DWORD written = 0;
    WriteFile(g_engineIn, data.data(), static_cast<DWORD>(data.size()), &written, nullptr);
}

DWORD WINAPI readerThreadProc(LPVOID) {
    char buffer[4096];
    std::string pending;
    DWORD read = 0;
    while (!g_shuttingDown && g_engineOut &&
           ReadFile(g_engineOut, buffer, sizeof(buffer), &read, nullptr) && read > 0) {
        pending.append(buffer, read);
        size_t pos;
        while ((pos = pending.find('\n')) != std::string::npos) {
            std::string line = pending.substr(0, pos);
            pending.erase(0, pos + 1);
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (g_hwnd)
                PostMessageW(g_hwnd, WM_APP_ENGINE_LINE, 0,
                             reinterpret_cast<LPARAM>(new std::string(line)));
        }
    }
    if (g_hwnd)
        PostMessageW(g_hwnd, WM_APP_ENGINE_EXIT, 0, 0);
    return 0;
}

bool startEngine() {
    std::wstring exe = findEngine();
    if (exe.empty())
        return false;

    size_t slash = exe.find_last_of(L"\\/");
    g_engineDir = slash == std::wstring::npos ? L"." : exe.substr(0, slash);
    g_evalFile = findNetIn(g_engineDir);

    SECURITY_ATTRIBUTES sa = {0};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE childInRead = nullptr, childInWrite = nullptr;
    HANDLE childOutRead = nullptr, childOutWrite = nullptr;
    if (!CreatePipe(&childInRead, &childInWrite, &sa, 0) ||
        !CreatePipe(&childOutRead, &childOutWrite, &sa, 0)) {
        MessageBoxW(g_hwnd, L"Failed to create pipes for the engine process.",
                    L"Fairy-Stockfish GUI", MB_OK | MB_ICONERROR);
        return false;
    }
    SetHandleInformation(childInWrite, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(childOutRead, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si = {0};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = childInRead;
    si.hStdOutput = childOutWrite;
    si.hStdError = childOutWrite;

    PROCESS_INFORMATION pi = {0};
    std::wstring commandLine = L"\"" + exe + L"\"";
    std::vector<wchar_t> cmdBuffer(commandLine.begin(), commandLine.end());
    cmdBuffer.push_back(L'\0');

    BOOL ok = CreateProcessW(
        exe.c_str(), cmdBuffer.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
        nullptr, g_engineDir.c_str(), &si, &pi);

    CloseHandle(childInRead);
    CloseHandle(childOutWrite);

    if (!ok) {
        CloseHandle(childInWrite);
        CloseHandle(childOutRead);
        MessageBoxW(g_hwnd, L"Failed to start the Fairy-Stockfish engine.",
                    L"Fairy-Stockfish GUI", MB_OK | MB_ICONERROR);
        return false;
    }

    g_engineProcess = pi.hProcess;
    g_engineIn = childInWrite;
    g_engineOut = childOutRead;
    CloseHandle(pi.hThread);

    g_readerThread = CreateThread(nullptr, 0, readerThreadProc, nullptr, 0, nullptr);

    // Load the optional variant configuration shipped next to the engine.
    std::wstring variantsPath = g_engineDir + L"\\variants.ini";
    if (fileExists(variantsPath))
        sendEngine("load variants.ini");
    sendEngine("uci");
    return true;
}

void shutdownEngine() {
    if (g_shuttingDown)
        return;
    g_shuttingDown = true;

    if (g_engineIn) {
        sendEngine("quit");
        CloseHandle(g_engineIn);
        g_engineIn = nullptr;
    }
    if (g_engineProcess) {
        WaitForSingleObject(g_engineProcess, 750);
        TerminateProcess(g_engineProcess, 0);
        CloseHandle(g_engineProcess);
        g_engineProcess = nullptr;
    }
    if (g_engineOut) {
        CloseHandle(g_engineOut);
        g_engineOut = nullptr;
    }
    if (g_readerThread) {
        WaitForSingleObject(g_readerThread, 500);
        CloseHandle(g_readerThread);
        g_readerThread = nullptr;
    }
}

// ---------------------------------------------------------------------------
// Position / FEN handling
// ---------------------------------------------------------------------------
void parseFen(const std::string& fen) {
    std::istringstream iss(fen);
    std::string boardToken, side;
    iss >> boardToken >> side;
    g_whiteToMove = side != "b";
    g_holdings.clear();

    std::string board = boardToken;
    size_t lb = board.find('[');
    if (lb != std::string::npos) {
        size_t rb = board.find(']', lb);
        g_holdings = widen(board.substr(lb + 1, rb == std::string::npos ? rb : rb - lb - 1));
        board = board.substr(0, lb);
    }

    std::vector<std::string> rankStrings;
    size_t start = 0;
    while (true) {
        size_t slash = board.find('/', start);
        if (slash == std::string::npos) {
            rankStrings.push_back(board.substr(start));
            break;
        }
        rankStrings.push_back(board.substr(start, slash - start));
        start = slash + 1;
    }

    g_ranks = static_cast<int>(rankStrings.size());
    g_files = 0;
    std::vector<std::vector<Cell>> parsed(g_ranks);

    for (int ri = 0; ri < g_ranks; ++ri) {
        int rank = g_ranks - 1 - ri;
        const std::string& s = rankStrings[ri];
        for (size_t i = 0; i < s.size();) {
            unsigned char c = static_cast<unsigned char>(s[i]);
            if (std::isdigit(c)) {
                int count = 0;
                while (i < s.size() && std::isdigit(static_cast<unsigned char>(s[i]))) {
                    count = count * 10 + (s[i] - '0');
                    ++i;
                }
                for (int k = 0; k < count; ++k)
                    parsed[rank].push_back(Cell());
            } else if (c == '*') {
                Cell cell;
                cell.empty = false;
                cell.wall = true;
                parsed[rank].push_back(cell);
                ++i;
            } else if (c == '+' && i + 1 < s.size()) {
                Cell cell;
                cell.empty = false;
                cell.promoted = true;
                cell.ch = static_cast<wchar_t>(s[i + 1]);
                cell.white = std::isupper(static_cast<unsigned char>(s[i + 1])) != 0;
                parsed[rank].push_back(cell);
                i += 2;
            } else {
                Cell cell;
                cell.empty = false;
                cell.ch = static_cast<wchar_t>(c);
                cell.white = std::isupper(c) != 0;
                parsed[rank].push_back(cell);
                ++i;
                if (i < s.size() && s[i] == '~') {
                    parsed[rank].back().promoted = true;
                    ++i;
                }
            }
        }
        g_files = std::max(g_files, static_cast<int>(parsed[rank].size()));
    }

    if (g_files == 0)
        g_files = 8;
    for (auto& row : parsed)
        row.resize(g_files);
    g_board.swap(parsed);
}

void parseCheckers(const std::string& line) {
    g_checkers.clear();
    std::istringstream iss(line.substr(std::string("Checkers:").size()));
    std::string sq;
    while (iss >> sq)
        g_checkers.push_back(widen(sq));
}

void parseVariantOption(const std::string& line) {
    // option name UCI_Variant type combo default chess var chess var ...
    std::istringstream iss(line);
    std::string token, type, def;
    iss >> token >> token >> token;  // option name UCI_Variant
    iss >> token >> type;            // type combo
    iss >> token >> def;             // default <value>

    std::vector<std::string> variants;
    while (iss >> token) {
        if (token == "var" && (iss >> token))
            variants.push_back(token);
    }
    g_variantList = variants;
    g_variantDefault = def;
}

// ---------------------------------------------------------------------------
// GUI state helpers
// ---------------------------------------------------------------------------
void setStatus(const std::wstring& text) {
    if (g_status)
        SetWindowTextW(g_status, text.c_str());
}

int currentMode() {
    int mode = static_cast<int>(SendMessageW(g_mode, CB_GETCURSEL, 0, 0));
    return mode < 0 ? 0 : mode;
}

bool humanControlsSide() {
    int mode = currentMode();
    if (mode == 0)
        return g_whiteToMove;
    if (mode == 1)
        return !g_whiteToMove;
    return true;
}

std::wstring selectedVariant() {
    int sel = static_cast<int>(SendMessageW(g_variant, CB_GETCURSEL, 0, 0));
    if (sel < 0)
        return L"chess";
    int len = static_cast<int>(SendMessageW(g_variant, CB_GETLBTEXTLEN, sel, 0));
    if (len <= 0)
        return L"chess";
    // CB_GETLBTEXT writes a terminating NUL in addition to the characters.
    std::wstring text(static_cast<size_t>(len) + 1, L'\0');
    SendMessageW(g_variant, CB_GETLBTEXT, sel, reinterpret_cast<LPARAM>(&text[0]));
    text.resize(static_cast<size_t>(len));
    return text;
}

void populateVariants() {
    std::wstring previous = g_variantName;
    SendMessageW(g_variant, CB_RESETCONTENT, 0, 0);
    int select = -1;
    for (int i = 0; i < static_cast<int>(g_variantList.size()); ++i) {
        std::wstring name = widen(g_variantList[i]);
        SendMessageW(g_variant, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name.c_str()));
        if (name == previous)
            select = i;
    }
    if (select < 0) {
        for (int i = 0; i < static_cast<int>(g_variantList.size()); ++i) {
            if (g_variantList[i] == g_variantDefault) {
                select = i;
                break;
            }
        }
    }
    if (select < 0 && !g_variantList.empty())
        select = 0;
    SendMessageW(g_variant, CB_SETCURSEL, select, 0);
    if (select >= 0)
        g_variantName = widen(g_variantList[select]);
}

void updateLastMove() {
    g_lastFrom.clear();
    g_lastTo.clear();
    if (g_moves.empty())
        return;

    const std::string& move = g_moves.back();
    size_t at = move.find('@');
    if (at != std::string::npos) {
        size_t pos = at + 1;
        std::string to;
        if (parseSquareToken(move, pos, to))
            g_lastTo = widen(to);
        return;
    }

    size_t pos = 0;
    std::string from, to;
    if (parseSquareToken(move, pos, from) && parseSquareToken(move, pos, to)) {
        g_lastFrom = widen(from);
        g_lastTo = widen(to);
    }
}

void updateMoveList() {
    SendMessageW(g_moveList, LB_RESETCONTENT, 0, 0);
    for (size_t i = 0; i < g_moves.size(); i += 2) {
        std::wstring line = std::to_wstring(i / 2 + 1) + L". " + widen(g_moves[i]);
        if (i + 1 < g_moves.size())
            line += L"   " + widen(g_moves[i + 1]);
        SendMessageW(g_moveList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(line.c_str()));
    }
    int count = static_cast<int>(SendMessageW(g_moveList, LB_GETCOUNT, 0, 0));
    if (count > 0)
        SendMessageW(g_moveList, LB_SETCURSEL, count - 1, 0);
}

void refreshPosition() {
    std::string command = "position startpos";
    if (!g_moves.empty()) {
        command += " moves";
        for (const auto& move : g_moves)
            command += " " + move;
    }
    sendEngine(command);
    sendEngine("d");
    // Fairy-Stockfish's UCI perft command emits one "move: nodes" line for
    // every legal root move, followed by "Nodes searched:". Use depth one
    // as a lightweight legal-move query for board markers and click handling.
    sendEngine("go perft 1");

    g_legalMoves.clear();
    g_checkers.clear();
    g_awaitingPerft = true;
    g_gameOver = false;
    g_selected = -1;
    g_dropPiece.clear();
    updateLastMove();
    updateMoveList();
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

void doNewGame() {
    g_pendingNewGame = false;
    g_pendingUndo = false;
    g_ignoreBestmove = false;
    g_moves.clear();
    g_gameOver = false;
    g_selected = -1;
    g_dropPiece.clear();
    g_lastFrom.clear();
    g_lastTo.clear();

    sendEngine("ucinewgame");
    if (!g_evalFile.empty())
        sendEngine("setoption name EvalFile value " + narrow(g_evalFile));
    sendEngine("setoption name UCI_Variant value " + narrow(g_variantName));
    refreshPosition();
    setStatus(L"New game: " + g_variantName);
}

void requestNewGame() {
    if (!g_engineReady)
        return;
    g_variantName = selectedVariant();
    if (g_engineThinking) {
        g_pendingNewGame = true;
        g_pendingUndo = false;
        sendEngine("stop");
    } else if (g_awaitingPerft) {
        g_pendingNewGame = true;
        g_pendingUndo = false;
    } else {
        doNewGame();
    }
}

void doUndo() {
    if (g_moves.empty())
        return;
    size_t pops = 1;
    int mode = currentMode();
    if ((mode == 0 || mode == 1) && g_moves.size() >= 2)
        pops = 2;
    if (pops > g_moves.size())
        pops = 1;
    g_moves.resize(g_moves.size() - pops);
    g_gameOver = false;
    refreshPosition();
}

void requestUndo() {
    if (g_moves.empty() || g_pendingUndo)
        return;
    if (g_engineThinking) {
        g_pendingUndo = true;
        g_pendingNewGame = false;
        sendEngine("stop");
    } else if (g_awaitingPerft) {
        g_pendingUndo = true;
        g_pendingNewGame = false;
    } else {
        doUndo();
    }
}

void startEngineThink() {
    if (!g_engineReady || g_engineThinking || g_awaitingPerft || g_gameOver)
        return;

    wchar_t buffer[32] = {0};
    GetWindowTextW(g_timeEdit, buffer, 31);
    int movetime = buffer[0] ? _wtoi(buffer) : 1000;
    movetime = std::max(10, std::min(movetime, 120000));

    g_engineThinking = true;
    setStatus(L"Engine is thinking...");
    sendEngine("go movetime " + std::to_string(movetime));
}

void maybeStartEngine() {
    if (!g_engineReady || g_engineThinking || g_awaitingPerft || g_gameOver)
        return;
    int mode = currentMode();
    if ((mode == 0 && !g_whiteToMove) || (mode == 1 && g_whiteToMove))
        startEngineThink();
}

void applyMove(const std::string& move) {
    g_moves.push_back(move);
    g_gameOver = false;
    refreshPosition();
}

void chooseAndApplyMove(const std::vector<std::string>& candidates, int x, int y) {
    if (candidates.empty())
        return;
    if (candidates.size() == 1) {
        applyMove(candidates[0]);
        return;
    }

    HMENU menu = CreatePopupMenu();
    for (size_t i = 0; i < candidates.size(); ++i)
        AppendMenuW(menu, MF_STRING, i + 1, widen(candidates[i]).c_str());

    POINT pt = {x, y};
    ClientToScreen(g_hwnd, &pt);
    int choice = TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD, pt.x, pt.y, 0,
                                g_hwnd, nullptr);
    DestroyMenu(menu);
    if (choice > 0 && choice <= static_cast<int>(candidates.size()))
        applyMove(candidates[choice - 1]);
}

std::string dropPrefix(wchar_t piece) {
    return std::string(1, static_cast<char>(std::towupper(piece)));
}

bool hasAnyMoveFrom(const std::string& from) {
    for (const auto& move : g_legalMoves) {
        if (move.find('@') != std::string::npos)
            continue;
        size_t pos = 0;
        std::string f;
        if (parseSquareToken(move, pos, f) && f == from)
            return true;
    }
    return false;
}

bool isCheckerSquare(const std::string& square) {
    return std::find(g_checkers.begin(), g_checkers.end(), widen(square)) != g_checkers.end();
}

bool isLegalDestination(const std::string& square) {
    if (!g_dropPiece.empty()) {
        std::string prefix = dropPrefix(g_dropPiece[0]) + "@";
        for (const auto& move : g_legalMoves) {
            if (move.rfind(prefix, 0) != 0)
                continue;
            size_t pos = move.find('@') + 1;
            std::string target;
            if (parseSquareToken(move, pos, target) && target == square)
                return true;
        }
        return false;
    }

    if (g_selected < 0)
        return false;
    std::string from = squareName(g_selected % g_files, g_selected / g_files);
    for (const auto& move : g_legalMoves) {
        if (move.find('@') != std::string::npos)
            continue;
        size_t pos = 0;
        std::string f, t;
        if (parseSquareToken(move, pos, f) && f == from &&
            parseSquareToken(move, pos, t) && t == square)
            return true;
    }
    return false;
}

bool squareFromPoint(int x, int y, int& file, int& rank) {
    if (x < g_boardRect.left || x >= g_boardRect.right ||
        y < g_boardRect.top || y >= g_boardRect.bottom)
        return false;
    int col = (x - g_boardRect.left) / g_square;
    int row = (y - g_boardRect.top) / g_square;
    if (col < 0 || col >= g_files || row < 0 || row >= g_ranks)
        return false;
    file = g_flipped ? g_files - 1 - col : col;
    rank = g_flipped ? row : g_ranks - 1 - row;
    return true;
}

void handleBoardClick(int x, int y) {
    if (!g_engineReady || g_gameOver || g_awaitingPerft || g_engineThinking)
        return;
    if (!humanControlsSide())
        return;

    int file, rank;
    if (!squareFromPoint(x, y, file, rank))
        return;
    std::string square = squareName(file, rank);

    if (!g_dropPiece.empty()) {
        std::string prefix = dropPrefix(g_dropPiece[0]) + "@";
        std::vector<std::string> candidates;
        for (const auto& move : g_legalMoves) {
            if (move.rfind(prefix, 0) != 0)
                continue;
            size_t pos = move.find('@') + 1;
            std::string target;
            if (parseSquareToken(move, pos, target) && target == square)
                candidates.push_back(move);
        }
        g_dropPiece.clear();
        if (!candidates.empty())
            chooseAndApplyMove(candidates, x, y);
        else
            setStatus(L"That drop is not legal.");
        InvalidateRect(g_hwnd, nullptr, FALSE);
        return;
    }

    if (g_selected < 0) {
        if (hasAnyMoveFrom(square)) {
            g_selected = rank * g_files + file;
            InvalidateRect(g_hwnd, nullptr, FALSE);
        }
        return;
    }

    std::string from = squareName(g_selected % g_files, g_selected / g_files);
    if (from == square) {
        g_selected = -1;
        InvalidateRect(g_hwnd, nullptr, FALSE);
        return;
    }

    std::vector<std::string> candidates;
    for (const auto& move : g_legalMoves) {
        if (move.find('@') != std::string::npos)
            continue;
        size_t pos = 0;
        std::string f, t;
        if (parseSquareToken(move, pos, f) && parseSquareToken(move, pos, t) &&
            f == from && t == square)
            candidates.push_back(move);
    }

    g_selected = -1;
    if (!candidates.empty())
        chooseAndApplyMove(candidates, x, y);
    else if (hasAnyMoveFrom(square))
        g_selected = rank * g_files + file;
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

// ---------------------------------------------------------------------------
// Engine output handling
// ---------------------------------------------------------------------------
void onPerftDone() {
    g_awaitingPerft = false;

    if (g_pendingNewGame) {
        doNewGame();
        return;
    }
    if (g_pendingUndo) {
        g_pendingUndo = false;
        doUndo();
        return;
    }

    g_gameOver = g_legalMoves.empty();
    if (g_gameOver) {
        setStatus(g_checkers.empty() ? L"Game over: no legal moves."
                                     : L"Game over: checkmate.");
    } else {
        int mode = currentMode();
        if (mode == 0)
            setStatus(g_whiteToMove ? L"Your move (White)." : L"Engine to move.");
        else if (mode == 1)
            setStatus(g_whiteToMove ? L"Engine to move." : L"Your move (Black).");
        else if (mode == 2)
            setStatus(g_whiteToMove ? L"White to move." : L"Black to move.");
        else
            setStatus(g_whiteToMove ? L"Analysis: White to move." : L"Analysis: Black to move.");
    }

    // Recreate the hand buttons for the side to move.
    for (HWND button : g_handButtons)
        DestroyWindow(button);
    g_handButtons.clear();
    g_handButtonChars.clear();

    if (!g_gameOver && !g_holdings.empty()) {
        std::map<wchar_t, int> counts;
        for (wchar_t c : g_holdings) {
            if (c == L'-' || c == L' ')
                continue;
            bool white = std::iswupper(c) != 0;
            if (white != g_whiteToMove)
                continue;
            counts[c]++;
        }
        int id = IDC_HAND_BASE;
        for (const auto& entry : counts) {
            std::wstring label(1, std::towupper(entry.first));
            if (entry.second > 1)
                label += L" x" + std::to_wstring(entry.second);
            HWND button = CreateWindowExW(
                0, L"BUTTON", label.c_str(), WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                0, 0, 56, 26, g_hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id++)),
                g_inst, nullptr);
            SendMessageW(button, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiFont), TRUE);
            g_handButtons.push_back(button);
            g_handButtonChars.push_back(entry.first);
        }
    }

    // Force a relayout so the hand row appears/disappears.
    RECT rc;
    GetClientRect(g_hwnd, &rc);
    PostMessageW(g_hwnd, WM_SIZE, SIZE_RESTORED, MAKELPARAM(rc.right, rc.bottom));
    InvalidateRect(g_hwnd, nullptr, FALSE);
    maybeStartEngine();
}

void handleEngineLine(const std::string& line) {
    if (line == "uciok") {
        populateVariants();
        if (g_reloading) {
            g_reloading = false;
            doNewGame();
        } else if (!g_started) {
            sendEngine("isready");
        }
        return;
    }
    if (line == "readyok") {
        g_engineReady = true;
        if (!g_started) {
            g_started = true;
            doNewGame();
        }
        return;
    }
    if (line.rfind("option name UCI_Variant ", 0) == 0) {
        parseVariantOption(line);
        return;
    }
    if (line.rfind("Fen: ", 0) == 0) {
        parseFen(line.substr(5));
        InvalidateRect(g_hwnd, nullptr, FALSE);
        return;
    }
    if (line.rfind("Checkers:", 0) == 0) {
        parseCheckers(line);
        return;
    }
    if (line.rfind("bestmove", 0) == 0) {
        g_engineThinking = false;

        if (g_pendingNewGame) {
            doNewGame();
            return;
        }
        if (g_pendingUndo) {
            g_pendingUndo = false;
            doUndo();
            return;
        }
        if (g_ignoreBestmove) {
            g_ignoreBestmove = false;
            maybeStartEngine();
            return;
        }
        if (g_awaitingPerft || g_gameOver) {
            maybeStartEngine();
            return;
        }

        std::istringstream iss(line);
        std::string token, move;
        iss >> token >> move;
        if (move.empty() || move == "(none)" || move == "0000") {
            g_gameOver = true;
            setStatus(L"Game over.");
        } else {
            applyMove(move);
            setStatus(L"Engine played " + widen(move));
        }
        return;
    }
    if (line.rfind("info string ERROR", 0) == 0) {
        setStatus(widen(line.substr(12)));
        return;
    }
    if (line.rfind("info ", 0) == 0 && g_engineThinking) {
        std::istringstream iss(line);
        std::string token, depth, score, pv;
        while (iss >> token) {
            if (token == "depth") {
                iss >> depth;
            } else if (token == "score") {
                std::string type, value;
                iss >> type >> value;
                if (type == "cp") {
                    char buffer[64];
                    std::snprintf(buffer, sizeof(buffer), "%+.2f", std::atoi(value.c_str()) / 100.0);
                    score = buffer;
                } else if (type == "mate") {
                    score = "mate " + value;
                }
            } else if (token == "pv") {
                iss >> pv;
                break;
            }
        }
        std::wstring text = L"Thinking";
        if (!depth.empty())
            text += L" depth " + widen(depth);
        if (!score.empty())
            text += L", eval " + widen(score);
        if (!pv.empty())
            text += L", pv " + widen(pv);
        setStatus(text);
        return;
    }
    if (g_awaitingPerft) {
        if (line.rfind("Nodes searched:", 0) == 0) {
            onPerftDone();
            return;
        }
        size_t colon = line.rfind(':');
        if (colon != std::string::npos && colon > 0) {
            std::string move = trim(line.substr(0, colon));
            std::string count = trim(line.substr(colon + 1));
            if (!move.empty() && !count.empty() &&
                count.find_first_not_of("0123456789") == std::string::npos)
                g_legalMoves.push_back(move);
        }
    }
}

// ---------------------------------------------------------------------------
// Painting
// ---------------------------------------------------------------------------
void ensureFonts(int square) {
    int wanted = std::max(12, square * 7 / 10);
    if (g_pieceFont && g_pieceFontSize == wanted)
        return;
    if (g_pieceFont)
        DeleteObject(g_pieceFont);
    if (g_letterFont)
        DeleteObject(g_letterFont);
    if (g_coordFont)
        DeleteObject(g_coordFont);

    g_pieceFont = CreateFontW(
        -wanted, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI Symbol");
    g_letterFont = CreateFontW(
        -std::max(12, square / 2), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_coordFont = CreateFontW(
        -std::max(10, square / 6), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
        OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_pieceFontSize = wanted;
}

wchar_t pieceGlyph(wchar_t ch, bool white) {
    switch (std::towupper(ch)) {
        case L'K': return white ? L'\u2654' : L'\u265A';
        case L'Q': return white ? L'\u2655' : L'\u265B';
        case L'R': return white ? L'\u2656' : L'\u265C';
        case L'B': return white ? L'\u2657' : L'\u265D';
        case L'N': return white ? L'\u2658' : L'\u265E';
        case L'P': return white ? L'\u2659' : L'\u265F';
        default: return 0;
    }
}

void drawOutlinedText(HDC dc, const std::wstring& text, const RECT& rect, HFONT font,
                      COLORREF fill, COLORREF outline) {
    HGDIOBJ oldFont = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    const int flags = DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX;

    SetTextColor(dc, outline);
    for (int dx = -1; dx <= 1; ++dx) {
        for (int dy = -1; dy <= 1; ++dy) {
            if (dx == 0 && dy == 0)
                continue;
            RECT r = rect;
            OffsetRect(&r, dx, dy);
            DrawTextW(dc, text.c_str(), -1, &r, flags);
        }
    }
    SetTextColor(dc, fill);
    RECT r = rect;
    DrawTextW(dc, text.c_str(), -1, &r, flags);
    SelectObject(dc, oldFont);
}

void drawCell(HDC dc, const Cell& cell, const RECT& rect, int square) {
    if (cell.empty)
        return;

    if (cell.wall) {
        HBRUSH brush = CreateSolidBrush(RGB(85, 85, 85));
        FillRect(dc, &rect, brush);
        DeleteObject(brush);
        drawOutlinedText(dc, L"*", rect, g_letterFont, RGB(220, 220, 220), RGB(40, 40, 40));
        return;
    }

    wchar_t glyph = pieceGlyph(cell.ch, cell.white);
    std::wstring text;
    HFONT font = g_letterFont;
    if (glyph) {
        text.assign(1, glyph);
        font = g_pieceFont;
    } else {
        text.assign(1, std::towupper(cell.ch));
    }

    COLORREF fill = cell.white ? RGB(250, 250, 250) : RGB(25, 25, 25);
    COLORREF outline = cell.white ? RGB(30, 30, 30) : RGB(235, 235, 235);
    drawOutlinedText(dc, text, rect, font, fill, outline);

    if (cell.promoted) {
        int radius = std::max(3, square / 12);
        int cx = rect.right - radius - 2;
        int cy = rect.top + radius + 2;
        HBRUSH brush = CreateSolidBrush(RGB(220, 40, 40));
        HGDIOBJ oldBrush = SelectObject(dc, brush);
        HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
        Ellipse(dc, cx - radius, cy - radius, cx + radius, cy + radius);
        SelectObject(dc, oldPen);
        SelectObject(dc, oldBrush);
        DeleteObject(brush);
    }
}

void drawBoard(HDC dc) {
    if (g_board.empty() || g_files <= 0 || g_ranks <= 0)
        return;

    ensureFonts(g_square);
    int square = g_square;

    RECT border = g_boardRect;
    InflateRect(&border, 3, 3);
    HBRUSH borderBrush = CreateSolidBrush(RGB(70, 50, 30));
    FrameRect(dc, &border, borderBrush);
    DeleteObject(borderBrush);

    for (int row = 0; row < g_ranks; ++row) {
        for (int col = 0; col < g_files; ++col) {
            int file = g_flipped ? g_files - 1 - col : col;
            int rank = g_flipped ? row : g_ranks - 1 - row;

            RECT cellRect = {
                g_boardRect.left + col * square,
                g_boardRect.top + row * square,
                g_boardRect.left + (col + 1) * square,
                g_boardRect.top + (row + 1) * square
            };

            bool dark = ((file + rank) & 1) == 0;
            COLORREF color = dark ? RGB(181, 136, 99) : RGB(240, 217, 181);
            std::string name = squareName(file, rank);

            if (widen(name) == g_lastFrom || widen(name) == g_lastTo)
                color = dark ? RGB(170, 162, 58) : RGB(225, 222, 110);
            if (g_selected == rank * g_files + file)
                color = RGB(106, 168, 209);

            HBRUSH brush = CreateSolidBrush(color);
            FillRect(dc, &cellRect, brush);
            DeleteObject(brush);

            if (isCheckerSquare(name)) {
                HPEN pen = CreatePen(PS_SOLID, 3, RGB(220, 40, 40));
                HGDIOBJ oldPen = SelectObject(dc, pen);
                HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
                Rectangle(dc, cellRect.left + 1, cellRect.top + 1, cellRect.right - 1, cellRect.bottom - 1);
                SelectObject(dc, oldBrush);
                SelectObject(dc, oldPen);
                DeleteObject(pen);
            }

            if (isLegalDestination(name)) {
                int radius = std::max(4, square / 8);
                int cx = (cellRect.left + cellRect.right) / 2;
                int cy = (cellRect.top + cellRect.bottom) / 2;
                HBRUSH dot = CreateSolidBrush(RGB(50, 110, 60));
                HGDIOBJ oldBrush = SelectObject(dc, dot);
                HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
                Ellipse(dc, cx - radius, cy - radius, cx + radius, cy + radius);
                SelectObject(dc, oldPen);
                SelectObject(dc, oldBrush);
                DeleteObject(dot);
            }

            if (rank < static_cast<int>(g_board.size()) && file < static_cast<int>(g_board[rank].size()))
                drawCell(dc, g_board[rank][file], cellRect, square);

            // Coordinates: rank numbers on the left edge, file letters on the bottom edge.
            COLORREF coordColor = dark ? RGB(240, 217, 181) : RGB(120, 80, 50);
            HGDIOBJ oldFont = SelectObject(dc, g_coordFont);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, coordColor);
            if (col == 0) {
                RECT r = cellRect;
                r.left += 3;
                r.top += 1;
                std::wstring label = std::to_wstring(rank + 1);
                DrawTextW(dc, label.c_str(), -1, &r, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);
            }
            if (row == g_ranks - 1) {
                RECT r = cellRect;
                r.right -= 3;
                r.bottom -= 1;
                std::wstring label(1, static_cast<wchar_t>(L'a' + file));
                DrawTextW(dc, label.c_str(), -1, &r, DT_RIGHT | DT_BOTTOM | DT_SINGLELINE | DT_NOPREFIX);
            }
            SelectObject(dc, oldFont);
        }
    }
}

void onPaint() {
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(g_hwnd, &ps);
    RECT client;
    GetClientRect(g_hwnd, &client);

    HDC memory = CreateCompatibleDC(hdc);
    HBITMAP bitmap = CreateCompatibleBitmap(hdc, client.right, client.bottom);
    HGDIOBJ oldBitmap = SelectObject(memory, bitmap);

    HBRUSH background = CreateSolidBrush(GetSysColor(COLOR_BTNFACE));
    FillRect(memory, &client, background);
    DeleteObject(background);

    drawBoard(memory);

    BitBlt(hdc, 0, 0, client.right, client.bottom, memory, 0, 0, SRCCOPY);
    SelectObject(memory, oldBitmap);
    DeleteObject(bitmap);
    DeleteDC(memory);
    EndPaint(g_hwnd, &ps);
}

// ---------------------------------------------------------------------------
// Layout
// ---------------------------------------------------------------------------
void layoutHandButtons() {
    int x = g_handRect.left;
    int y = g_handRect.top;
    for (HWND button : g_handButtons) {
        MoveWindow(button, x, y, 56, 26, TRUE);
        x += 62;
    }
}

void layout() {
    RECT client;
    GetClientRect(g_hwnd, &client);
    int width = client.right;
    int height = client.bottom;

    const int statusHeight = 24;
    const int toolbarHeight = 72;
    const int rightWidth = 230;
    int handHeight = g_handButtons.empty() ? 0 : 36;

    MoveWindow(g_status, 0, height - statusHeight, width, statusHeight, TRUE);
    MoveWindow(g_moveList, width - rightWidth + 10, toolbarHeight + 10,
               rightWidth - 20, height - toolbarHeight - statusHeight - 20, TRUE);

    int areaX = 10;
    int areaY = toolbarHeight + handHeight + 10;
    int areaWidth = std::max(100, width - rightWidth - 30);
    int areaHeight = std::max(100, height - toolbarHeight - handHeight - statusHeight - 30);

    int square = std::min(areaWidth / g_files, areaHeight / g_ranks);
    square = std::max(20, std::min(square, 110));
    g_square = square;

    int boardWidth = square * g_files;
    int boardHeight = square * g_ranks;
    g_boardRect.left = areaX + (areaWidth - boardWidth) / 2;
    g_boardRect.top = areaY + (areaHeight - boardHeight) / 2;
    g_boardRect.right = g_boardRect.left + boardWidth;
    g_boardRect.bottom = g_boardRect.top + boardHeight;

    g_handRect.left = areaX;
    g_handRect.top = toolbarHeight + 2;
    g_handRect.right = areaX + areaWidth;
    g_handRect.bottom = g_handRect.top + 30;
    layoutHandButtons();

    InvalidateRect(g_hwnd, nullptr, FALSE);
}

// ---------------------------------------------------------------------------
// Window procedure
// ---------------------------------------------------------------------------
void createControls(HWND hwnd) {
    g_uiFont = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));

    auto makeControl = [&](DWORD exStyle, const wchar_t* cls, const wchar_t* text,
                           DWORD style, int id) {
        HWND control = CreateWindowExW(exStyle, cls, text,
                                       WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10,
                                       hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                       g_inst, nullptr);
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiFont), TRUE);
        return control;
    };

    makeControl(0, L"STATIC", L"Variant:", SS_LEFT, -1);
    g_variant = makeControl(0, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, IDC_VARIANT);
    makeControl(0, L"STATIC", L"Mode:", SS_LEFT, -1);
    g_mode = makeControl(0, L"COMBOBOX", L"", CBS_DROPDOWNLIST, IDC_MODE);
    makeControl(0, L"BUTTON", L"New game", BS_PUSHBUTTON, IDC_NEW);
    makeControl(0, L"BUTTON", L"Undo", BS_PUSHBUTTON, IDC_UNDO);
    makeControl(0, L"BUTTON", L"Flip board", BS_PUSHBUTTON, IDC_FLIP);
    makeControl(0, L"BUTTON", L"Engine move", BS_PUSHBUTTON, IDC_ENGINE_MOVE);
    makeControl(0, L"STATIC", L"Move:", SS_LEFT, -1);
    g_moveEdit = makeControl(WS_EX_CLIENTEDGE, L"EDIT", L"", ES_AUTOHSCROLL, IDC_MOVE_EDIT);
    makeControl(0, L"BUTTON", L"Play", BS_PUSHBUTTON, IDC_MOVE_PLAY);
    makeControl(0, L"STATIC", L"Think time (ms):", SS_LEFT, -1);
    g_timeEdit = makeControl(WS_EX_CLIENTEDGE, L"EDIT", L"1000", ES_AUTOHSCROLL | ES_NUMBER, IDC_TIME_EDIT);
    makeControl(0, L"BUTTON", L"Load variants...", BS_PUSHBUTTON, IDC_LOAD_VARIANTS);
    g_moveList = makeControl(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                             LBS_NOTIFY | WS_VSCROLL | WS_BORDER, IDC_MOVE_LIST);
    g_status = makeControl(0, L"STATIC", L"Starting engine...", SS_LEFT | SS_CENTERIMAGE | WS_BORDER,
                           IDC_STATUS);

    const wchar_t* modes[] = {
        L"You play White",
        L"You play Black",
        L"Two players",
        L"Analysis"
    };
    for (const wchar_t* mode : modes)
        SendMessageW(g_mode, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(mode));
    SendMessageW(g_mode, CB_SETCURSEL, 0, 0);
}

void layoutToolbar() {
    MoveWindow(g_variantLabel, 10, 13, 52, 20, TRUE);
    MoveWindow(g_variant, 64, 10, 200, 200, TRUE);

    MoveWindow(g_modeLabel, 274, 13, 42, 20, TRUE);
    MoveWindow(g_mode, 318, 10, 170, 200, TRUE);

    MoveWindow(GetDlgItem(g_hwnd, IDC_NEW), 500, 10, 80, 24, TRUE);
    MoveWindow(GetDlgItem(g_hwnd, IDC_UNDO), 586, 10, 70, 24, TRUE);
    MoveWindow(GetDlgItem(g_hwnd, IDC_FLIP), 662, 10, 80, 24, TRUE);
    MoveWindow(GetDlgItem(g_hwnd, IDC_ENGINE_MOVE), 748, 10, 100, 24, TRUE);

    MoveWindow(g_moveLabel, 10, 45, 42, 20, TRUE);
    MoveWindow(g_moveEdit, 54, 42, 100, 24, TRUE);
    MoveWindow(GetDlgItem(g_hwnd, IDC_MOVE_PLAY), 160, 42, 55, 24, TRUE);

    MoveWindow(g_timeLabel, 227, 45, 105, 20, TRUE);
    MoveWindow(g_timeEdit, 334, 42, 60, 24, TRUE);
    MoveWindow(GetDlgItem(g_hwnd, IDC_LOAD_VARIANTS), 406, 42, 120, 24, TRUE);
}

void onCommand(WPARAM wParam, LPARAM lParam) {
    int id = LOWORD(wParam);
    int notification = HIWORD(wParam);

    if (id == IDC_NEW && notification == BN_CLICKED) {
        requestNewGame();
    } else if (id == IDC_UNDO && notification == BN_CLICKED) {
        requestUndo();
    } else if (id == IDC_FLIP && notification == BN_CLICKED) {
        g_flipped = !g_flipped;
        InvalidateRect(g_hwnd, nullptr, FALSE);
    } else if (id == IDC_ENGINE_MOVE && notification == BN_CLICKED) {
        startEngineThink();
    } else if (id == IDC_MOVE_PLAY && notification == BN_CLICKED) {
        wchar_t buffer[128] = {0};
        GetWindowTextW(g_moveEdit, buffer, 127);
        std::string move = trim(narrow(buffer));
        if (move.empty())
            return;
        if (!g_engineReady || g_gameOver || g_awaitingPerft || g_engineThinking ||
            !humanControlsSide()) {
            setStatus(L"It is not your turn.");
            return;
        }
        if (std::find(g_legalMoves.begin(), g_legalMoves.end(), move) == g_legalMoves.end()) {
            setStatus(L"Illegal move: " + widen(move));
            return;
        }
        SetWindowTextW(g_moveEdit, L"");
        applyMove(move);
    } else if (id == IDC_LOAD_VARIANTS && notification == BN_CLICKED) {
        if (g_engineThinking || g_awaitingPerft) {
            setStatus(L"Please wait until the engine finishes its current task.");
            return;
        }
        wchar_t file[MAX_PATH] = {0};
        OPENFILENAMEW ofn = {0};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = g_hwnd;
        ofn.lpstrFilter = L"Variant configuration (*.ini)\0*.ini\0All files (*.*)\0*.*\0";
        ofn.lpstrFile = file;
        ofn.nMaxFile = MAX_PATH;
        ofn.lpstrTitle = L"Load a variant configuration file";
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
        if (GetOpenFileNameW(&ofn)) {
            g_reloading = true;
            sendEngine("load " + narrowPath(file));
            sendEngine("uci");
        }
    } else if (id == IDC_VARIANT && notification == CBN_SELCHANGE) {
        requestNewGame();
    } else if (id == IDC_MODE && notification == CBN_SELCHANGE) {
        if (g_engineThinking) {
            int mode = currentMode();
            bool humanTurn = mode == 0 ? g_whiteToMove : mode == 1 ? !g_whiteToMove : true;
            if (mode == 2 || mode == 3 || humanTurn) {
                g_ignoreBestmove = true;
                sendEngine("stop");
            }
        }
        maybeStartEngine();
    } else if (id >= IDC_HAND_BASE &&
               id < IDC_HAND_BASE + static_cast<int>(g_handButtons.size())) {
        if (!humanControlsSide() || g_gameOver || g_awaitingPerft || g_engineThinking)
            return;
        g_dropPiece = g_handButtonChars[id - IDC_HAND_BASE];
        g_selected = -1;
        setStatus(L"Drop " + std::wstring(1, std::towupper(g_dropPiece[0])) +
                  L": click a destination square.");
        InvalidateRect(g_hwnd, nullptr, FALSE);
    }
}

LRESULT CALLBACK windowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_CREATE:
            createControls(hwnd);
            return 0;
        case WM_SIZE:
            layoutToolbar();
            layout();
            return 0;
        case WM_GETMINMAXINFO: {
            MINMAXINFO* info = reinterpret_cast<MINMAXINFO*>(lParam);
            info->ptMinTrackSize.x = 900;
            info->ptMinTrackSize.y = 650;
            return 0;
        }
        case WM_COMMAND:
            onCommand(wParam, lParam);
            return 0;
        case WM_LBUTTONDOWN:
            handleBoardClick(static_cast<short>(LOWORD(lParam)),
                             static_cast<short>(HIWORD(lParam)));
            return 0;
        case WM_PAINT:
            onPaint();
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_APP_ENGINE_LINE: {
            std::string* line = reinterpret_cast<std::string*>(lParam);
            if (line) {
                handleEngineLine(*line);
                delete line;
            }
            return 0;
        }
        case WM_APP_ENGINE_EXIT:
            g_engineReady = false;
            g_engineThinking = false;
            g_awaitingPerft = false;
            setStatus(L"The engine process has exited.");
            return 0;
        case WM_CLOSE:
            shutdownEngine();
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            if (g_pieceFont)
                DeleteObject(g_pieceFont);
            if (g_letterFont)
                DeleteObject(g_letterFont);
            if (g_coordFont)
                DeleteObject(g_coordFont);
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(hwnd, message, wParam, lParam);
    }
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand) {
    g_inst = instance;
    SetProcessDPIAware();

    INITCOMMONCONTROLSEX icc = {0};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES | ICC_BAR_CLASSES;
    InitCommonControlsEx(&icc);

    WNDCLASSW wc = {0};
    wc.lpfnWndProc = windowProc;
    wc.hInstance = instance;
    wc.lpszClassName = L"FairyStockfishGuiWindow";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wc.hbrBackground = nullptr;
    if (!RegisterClassW(&wc))
        return 1;

    g_hwnd = CreateWindowExW(
        0, wc.lpszClassName, L"Fairy-Stockfish GUI", WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 1000, 760,
        nullptr, nullptr, instance, nullptr);
    if (!g_hwnd)
        return 1;

    ShowWindow(g_hwnd, showCommand);
    UpdateWindow(g_hwnd);

    if (!startEngine()) {
        MessageBoxW(g_hwnd,
                    L"The GUI needs the Fairy-Stockfish engine to run.\n\n"
                    L"Build it with build-windows.cmd, or place the engine executable "
                    L"next to this GUI.",
                    L"Fairy-Stockfish GUI", MB_OK | MB_ICONERROR);
        DestroyWindow(g_hwnd);
    } else {
        MSG msg;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    return 0;
}