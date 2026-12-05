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
//      /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib comctl32.lib comdlg32.lib msimg32.lib winmm.lib gdiplus.lib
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
#include <mmsystem.h>
#include <objidl.h>
#include <gdiplus.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cwctype>
#include <cstring>
#include <memory>
#include <map>
#include <iterator>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

#include "BoardAnimation.h"
#include "PieceAssets.h"

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "msimg32.lib")
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "gdiplus.lib")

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
    IDC_CONSOLE_TOGGLE,
    IDC_CONSOLE_CLEAR,
    IDC_CONSOLE,
    IDC_HAND_BASE = 2000,
    IDT_ENGINE_STARTUP = 3001,
    IDT_ENGINE_PROBE,
    IDT_ANIMATION,
    IDT_CONSOLE_FLUSH
};

enum { IDM_ANIM_OFF = 4001, IDM_ANIM_FAST, IDM_ANIM_NORMAL, IDM_ANIM_SMOOTH };

const UINT WM_APP_ENGINE_LINE = WM_APP + 1;
const UINT WM_APP_ENGINE_EXIT = WM_APP + 2;
const UINT WM_APP_ENGINE_LOG = WM_APP + 3;
const UINT WM_APP_ENGINE_LAUNCHED = WM_APP + 4;
const UINT WM_APP_ENGINE_FAILED = WM_APP + 5;
using Clock = std::chrono::steady_clock;
struct EngineLine { std::string text; std::string raw; bool error; Clock::time_point time; };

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
HWND g_console = nullptr;
bool g_consoleVisible = true;
std::vector<std::wstring> g_stderrLines;
Clock::time_point g_spawnTime, g_uciTime;
int g_startupPhase = 0;
std::atomic<bool> g_uciReceived{false};

HANDLE g_engineProcess = nullptr;
HANDLE g_engineIn = nullptr;   // write end of the engine's stdin
HANDLE g_engineOut = nullptr;  // read end of the engine's stdout
HANDLE g_readerThread = nullptr;
HANDLE g_errorOut = nullptr;
HANDLE g_errorThread = nullptr;
HANDLE g_writerThread = nullptr;
HANDLE g_startThread = nullptr;
std::mutex g_queueMutex;
std::condition_variable g_queueChanged;
struct EngineCommand { std::string text; bool probe; };
std::deque<EngineCommand> g_commands;
bool g_writerStopping = false;
std::wstring g_engineDir;
std::string g_evalFile;
std::string g_variantsFile;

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

BoardAnimation g_animation;
int g_animationMs = 160;
double g_highlightElapsed = 1.0;
bool g_highlightActive = false;
bool g_animationTimerRunning = false, g_timerResolutionActive = false;
Clock::time_point g_lastFrame;
std::vector<std::vector<Cell>> g_beforeMove;
std::string g_pendingAnimationMove;
bool g_pendingDragged = false, g_applyDragged = false;
bool g_dragArmed = false, g_dragging = false, g_dragWaiting = false;
int g_dragSource = -1, g_dragX = 0, g_dragY = 0, g_pressX = 0, g_pressY = 0;
Cell g_dragCell;
HDC g_backDC = nullptr;
HBITMAP g_backBitmap = nullptr;
HGDIOBJ g_backOldBitmap = nullptr;
int g_backWidth = 0, g_backHeight = 0;
std::wstring g_consolePending;
Clock::time_point g_consoleBatchStart;


RECT g_boardRect = {0, 0, 0, 0};
RECT g_evalBarRect = {0, 0, 0, 0};
RECT g_handRect = {0, 0, 0, 0};
int g_square = 64;
double g_evalCpWhite = 0.0;
int g_evalMateWhite = 0;
bool g_evalValid = false;
bool g_evalIsMate = false;

HFONT g_uiFont = nullptr;
HFONT g_headingFont = nullptr;
HFONT g_moveFont = nullptr;
HFONT g_letterFont = nullptr;
HFONT g_coordFont = nullptr;
int g_fontSquare = 0;
bool g_gdiPlusReady = false;
const wchar_t* g_pieceTheme = L"cburnett";
struct SpriteSurface { HDC dc; HBITMAP bitmap; HGDIOBJ previous; };
struct SpriteSet { std::map<int, SpriteSurface> sizes; };
std::map<std::tuple<int, wchar_t, bool, bool, std::wstring, bool>, SpriteSet> g_spriteCache;
void clearSpriteCache();

HBRUSH g_backgroundBrush = nullptr;
HBRUSH g_headerBrush = nullptr;
HBRUSH g_surfaceBrush = nullptr;
HBRUSH g_inputBrush = nullptr;

constexpr COLORREF THEME_BACKGROUND = RGB(17, 23, 31);
constexpr COLORREF THEME_HEADER = RGB(24, 32, 42);
constexpr COLORREF THEME_SURFACE = RGB(31, 41, 53);
constexpr COLORREF THEME_INPUT = RGB(21, 29, 39);
constexpr COLORREF THEME_BORDER = RGB(49, 63, 78);
constexpr COLORREF THEME_TEXT = RGB(228, 236, 242);
constexpr COLORREF THEME_MUTED = RGB(143, 160, 176);
constexpr COLORREF THEME_ACCENT = RGB(69, 205, 183);
constexpr COLORREF THEME_ACCENT_DARK = RGB(28, 112, 105);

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
    // The engine opens narrow Windows paths. Use the short alias when available,
    // then the system ANSI code page, but never silently substitute characters.
    std::wstring candidate = path;
    DWORD needed = GetShortPathNameW(path.c_str(), nullptr, 0);
    if (needed > 0) {
        std::vector<wchar_t> shortPath(needed);
        DWORD written = GetShortPathNameW(path.c_str(), shortPath.data(), needed);
        if (written > 0 && written < needed)
            candidate.assign(shortPath.data(), written);
    }
    bool utf8 = GetACP() == CP_UTF8;
    BOOL usedDefault = FALSE;
    DWORD flags = utf8 ? 0 : WC_NO_BEST_FIT_CHARS;
    BOOL* used = utf8 ? nullptr : &usedDefault;
    int bytes = WideCharToMultiByte(CP_ACP, flags, candidate.c_str(), -1,
                                    nullptr, 0, nullptr, used);
    if (!bytes || usedDefault) return "";
    std::vector<char> result(bytes);
    if (!WideCharToMultiByte(CP_ACP, flags, candidate.c_str(), -1,
                             result.data(), bytes, nullptr, used) || usedDefault)
        return "";
    return std::string(result.data());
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
void shutdownEngine();

void postLog(const std::wstring& text) {
    auto* message = new std::wstring(text);
    if (!PostMessageW(g_hwnd, WM_APP_ENGINE_LOG, 0, reinterpret_cast<LPARAM>(message)))
        delete message;
}

void flushConsole() {
    KillTimer(g_hwnd, IDT_CONSOLE_FLUSH);
    if (g_consolePending.empty()) return;
    int length = GetWindowTextLengthW(g_console);
    if (length > 1000000) {
        SendMessageW(g_console, EM_SETSEL, 0, 250000);
        SendMessageW(g_console, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(L""));
    }
    length = GetWindowTextLengthW(g_console);
    SendMessageW(g_console, EM_SETSEL, length, length);
    SendMessageW(g_console, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(g_consolePending.c_str()));
    SendMessageW(g_console, EM_SCROLLCARET, 0, 0);
    g_consolePending.clear();
}

void appendConsole(const std::wstring& text) {
    SYSTEMTIME now;
    GetLocalTime(&now);
    wchar_t stamp[32];
    swprintf(stamp, 32, L"[%02u:%02u:%02u.%03u] ", now.wHour, now.wMinute,
             now.wSecond, now.wMilliseconds);
    // Batch noisy engine output rather than repeatedly updating the edit control.
    bool first = g_consolePending.empty();
    g_consolePending += std::wstring(stamp) + text + L"\r\n";
    if (g_consolePending.size() > 1000000) g_consolePending.erase(0, 250000);
    if (first) {
        g_consoleBatchStart = Clock::now();
        SetTimer(g_hwnd, IDT_CONSOLE_FLUSH, 40, nullptr);
    }
}

// Escape the actual bytes, including line endings and non-ASCII bytes, without
// changing the protocol line subsequently passed to the parser.
std::wstring escapeBytes(const std::string& bytes) {
    static const wchar_t hex[] = L"0123456789ABCDEF";
    std::wstring result = L"\"";
    for (unsigned char c : bytes) {
        if (c == '\r') result += L"\\r";
        else if (c == '\n') result += L"\\n";
        else if (c == '\t') result += L"\\t";
        else if (c == '\\') result += L"\\\\";
        else if (c == '"') result += L"\\\"";
        else if (c >= 32 && c < 127) result += static_cast<wchar_t>(c);
        else { result += L"\\x"; result += hex[c >> 4]; result += hex[c & 15]; }
    }
    return result + L"\"";
}

void sendEngine(const std::string& command, bool probe = false) {
    std::lock_guard<std::mutex> lock(g_queueMutex);
    if (g_writerStopping) return;
    g_commands.push_back({command, probe});
    g_queueChanged.notify_one();
}

DWORD WINAPI writerThreadProc(LPVOID input) {
    HANDLE pipe = static_cast<HANDLE>(input);
    for (;;) {
        EngineCommand command;
        {
            std::unique_lock<std::mutex> lock(g_queueMutex);
            g_queueChanged.wait(lock, [] { return g_writerStopping || !g_commands.empty(); });
            if (g_writerStopping) break;
            command = g_commands.front();
            g_commands.pop_front();
        }
        // The response may have arrived while the probe was waiting in the queue.
        if (command.probe && g_uciReceived.load()) {
            postLog(L"[diagnostic] uci probe cancelled: uciok already received");
            continue;
        }
        postLog(L">> " + widen(command.text));
        // WriteFile writes raw bytes directly to the anonymous pipe; there is no
        // userspace stream buffer to flush. FlushFileBuffers would wait for the
        // child to consume the bytes and can hang while it initializes.
        std::string data = command.text + "\r\n";
        size_t offset = 0;
        while (offset < data.size()) {
            DWORD written = 0;
            if (!WriteFile(pipe, data.data() + offset, static_cast<DWORD>(data.size() - offset), &written, nullptr) || !written) {
                DWORD error = GetLastError();
                postLog(L"stdin write failed after " + std::to_wstring(offset) + L" bytes (Windows error " + std::to_wstring(error) + L")");
                return 0;
            }
            offset += written;
        }
        postLog(L"[stdin] wrote " + std::to_wstring(offset) + L" bytes: " + escapeBytes(data));
        if (command.probe) postLog(L"[diagnostic] re-sent uci");
    }
    return 0;
}

struct ReaderArgs { HANDLE pipe; bool error; };
DWORD WINAPI readerThreadProc(LPVOID arg) {
    ReaderArgs args = *static_cast<ReaderArgs*>(arg);
    delete static_cast<ReaderArgs*>(arg);
    char buffer[4096];
    std::string pending;
    DWORD read = 0;
    auto deliver = [&](std::string raw) {
        std::string line = raw;
        if (!line.empty() && line.back() == '\n') line.pop_back();
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!args.error && line == "uciok") g_uciReceived.store(true);
        auto* item = new EngineLine{line, raw, args.error, Clock::now()};
        if (!PostMessageW(g_hwnd, WM_APP_ENGINE_LINE, 0, reinterpret_cast<LPARAM>(item)))
            delete item;
    };
    for (;;) {
        BOOL ok = ReadFile(args.pipe, buffer, sizeof(buffer), &read, nullptr);
        if (!ok || !read) {
            DWORD error = ok ? ERROR_SUCCESS : GetLastError();
            postLog(std::wstring(args.error ? L"[stderr]" : L"[stdout]") +
                    L" reader ended (Windows error " + std::to_wstring(error) + L")");
            break;
        }
        postLog(std::wstring(args.error ? L"[stderr] read " : L"[stdout] read ") +
                std::to_wstring(read) + L" bytes");
        pending.append(buffer, read);
        size_t pos;
        while ((pos = pending.find('\n')) != std::string::npos) {
            std::string raw = pending.substr(0, pos + 1);
            pending.erase(0, pos + 1);
            deliver(raw);
        }
    }
    if (!pending.empty()) deliver(pending);
    if (!args.error) PostMessageW(g_hwnd, WM_APP_ENGINE_EXIT, 0, 0);
    return 0;
}

// All potentially slow filesystem/process setup happens off the window thread.
DWORD WINAPI startEngineThread(LPVOID parameter) {
    std::wstring exe = *static_cast<std::wstring*>(parameter);
    delete static_cast<std::wstring*>(parameter);
    size_t slash = exe.find_last_of(L"\\/");
    // Preserve the root separator for an executable directly under C:\\ .
    g_engineDir = slash == 2 && exe.size() > 1 && exe[1] == L':'
                      ? exe.substr(0, 3) : exe.substr(0, slash);
    std::wstring net = findNetIn(g_engineDir);
    if (!net.empty()) {
        std::wstring path = g_engineDir + L"\\" + net;
        g_evalFile = narrowPath(path);
        postLog(g_evalFile.empty() ? L"NNUE path cannot be encoded for the engine: " + path
                                   : L"Adjacent NNUE: " + path);
    } else postLog(L"No adjacent nn-*.nnue found.");
    std::wstring variantsPath = g_engineDir + L"\\variants.ini";
    if (fileExists(variantsPath)) {
        g_variantsFile = narrowPath(variantsPath);
        if (g_variantsFile.empty())
            postLog(L"Variant path cannot be encoded for the engine: " + variantsPath);
    } else postLog(L"No variants.ini beside engine; using built-in variants.");
    SECURITY_ATTRIBUTES sa = {sizeof(sa), nullptr, TRUE};
    HANDLE inRead = nullptr, inWrite = nullptr, outRead = nullptr, outWrite = nullptr;
    HANDLE errRead = nullptr, errWrite = nullptr;
    auto close = [](HANDLE h) { if (h) CloseHandle(h); };
    if (!CreatePipe(&inRead, &inWrite, &sa, 0) ||
        !CreatePipe(&outRead, &outWrite, &sa, 0) ||
        !CreatePipe(&errRead, &errWrite, &sa, 0) ||
        !SetHandleInformation(inWrite, HANDLE_FLAG_INHERIT, 0) ||
        !SetHandleInformation(outRead, HANDLE_FLAG_INHERIT, 0) ||
        !SetHandleInformation(errRead, HANDLE_FLAG_INHERIT, 0)) {
        DWORD error = GetLastError();
        close(inRead); close(inWrite); close(outRead); close(outWrite); close(errRead); close(errWrite);
        postLog(L"Pipe setup failed (Windows error " + std::to_wstring(error) + L")");
        PostMessageW(g_hwnd, WM_APP_ENGINE_FAILED, 0, 0);
        return 0;
    }
    STARTUPINFOW si = {0};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = inRead; si.hStdOutput = outWrite; si.hStdError = errWrite;
    PROCESS_INFORMATION pi = {0};
    std::wstring commandLine = L"\"" + exe + L"\"";
    std::vector<wchar_t> cmd(commandLine.begin(), commandLine.end());
    cmd.push_back(L'\0');
    auto spawn = Clock::now();
    BOOL ok = CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                             nullptr, g_engineDir.c_str(), &si, &pi);
    DWORD error = ok ? 0 : GetLastError();
    close(inRead); close(outWrite); close(errWrite);
    if (!ok) {
        close(inWrite); close(outRead); close(errRead);
        postLog(L"Launch failed (Windows error " + std::to_wstring(error) + L")");
        PostMessageW(g_hwnd, WM_APP_ENGINE_FAILED, 0, 0);
        return 0;
    }
    g_engineProcess = pi.hProcess; g_engineIn = inWrite; g_engineOut = outRead; g_errorOut = errRead;
    CloseHandle(pi.hThread);
    g_spawnTime = spawn;
    postLog(L"Process launched, PID " + std::to_wstring(pi.dwProcessId));
    // Enqueue the initial command before the UI can schedule a retry.
    sendEngine("uci");
    PostMessageW(g_hwnd, WM_APP_ENGINE_LAUNCHED, 0, 0);
    auto startReader = [](HANDLE pipe, bool isError) -> HANDLE {
        auto* args = new ReaderArgs{pipe, isError};
        HANDLE thread = CreateThread(nullptr, 0, readerThreadProc, args, 0, nullptr);
        if (!thread) delete args;
        return thread;
    };
    g_readerThread = startReader(outRead, false);
    g_errorThread = startReader(errRead, true);
    g_writerThread = CreateThread(nullptr, 0, writerThreadProc, inWrite, 0, nullptr);
    if (!g_readerThread || !g_errorThread || !g_writerThread) {
        postLog(L"Failed to start engine I/O thread (Windows error " + std::to_wstring(GetLastError()) + L")");
        TerminateProcess(g_engineProcess, 1);
        PostMessageW(g_hwnd, WM_APP_ENGINE_FAILED, 0, 0);
        return 0;
    }
    return 0;
}

bool startEngine() {
    std::wstring exe = findEngine();
    if (exe.empty()) { appendConsole(L"No engine executable selected."); return false; }
    wchar_t full[MAX_PATH];
    DWORD n = GetFullPathNameW(exe.c_str(), MAX_PATH, full, nullptr);
    if (!n) {
        appendConsole(L"Could not resolve the engine executable (Windows error " +
                      std::to_wstring(GetLastError()) + L")");
        return false;
    }
    if (n >= MAX_PATH) {
        appendConsole(L"Engine executable path is too long.");
        return false;
    }
    exe = full;
    appendConsole(L"Engine executable: " + exe);
    auto* path = new std::wstring(exe);
    g_startThread = CreateThread(nullptr, 0, startEngineThread, path, 0, nullptr);
    if (!g_startThread) {
        DWORD error = GetLastError(); delete path;
        appendConsole(L"Startup thread failed (Windows error " + std::to_wstring(error) + L")");
        return false;
    }
    return true;
}

void shutdownEngine() {
    if (g_shuttingDown) return;
    g_shuttingDown = true;
    KillTimer(g_hwnd, IDT_ENGINE_STARTUP);
    KillTimer(g_hwnd, IDT_ENGINE_PROBE);
    if (g_startThread) { WaitForSingleObject(g_startThread, INFINITE); CloseHandle(g_startThread); g_startThread = nullptr; }
    {
        std::lock_guard<std::mutex> lock(g_queueMutex);
        g_writerStopping = true;
        g_commands.clear();
    }
    g_queueChanged.notify_all();
    // Termination also releases a writer blocked on a full stdin pipe and readers.
    if (g_engineProcess) { TerminateProcess(g_engineProcess, 0); WaitForSingleObject(g_engineProcess, INFINITE); }
    if (g_writerThread) { WaitForSingleObject(g_writerThread, INFINITE); CloseHandle(g_writerThread); }
    if (g_readerThread) { WaitForSingleObject(g_readerThread, INFINITE); CloseHandle(g_readerThread); }
    if (g_errorThread) { WaitForSingleObject(g_errorThread, INFINITE); CloseHandle(g_errorThread); }
    if (g_engineIn) CloseHandle(g_engineIn);
    if (g_engineOut) CloseHandle(g_engineOut);
    if (g_errorOut) CloseHandle(g_errorOut);
    if (g_engineProcess) CloseHandle(g_engineProcess);
    // Release any posted messages not dispatched before the window is destroyed.
    MSG msg;
    while (PeekMessageW(&msg, g_hwnd, WM_APP_ENGINE_LINE, WM_APP_ENGINE_LINE, PM_REMOVE))
        delete reinterpret_cast<EngineLine*>(msg.lParam);
    while (PeekMessageW(&msg, g_hwnd, WM_APP_ENGINE_LOG, WM_APP_ENGINE_LOG, PM_REMOVE))
        delete reinterpret_cast<std::wstring*>(msg.lParam);
}

// ---------------------------------------------------------------------------
// Position / FEN handling
// ---------------------------------------------------------------------------
void invalidateBoard() {
    RECT area = g_boardRect;
    InflateRect(&area, g_square + 12, g_square + 12);
    InvalidateRect(g_hwnd, &area, FALSE);
}

void stopAnimationTimer() {
    KillTimer(g_hwnd, IDT_ANIMATION);
    g_animationTimerRunning = false;
    if (g_timerResolutionActive) {
        timeEndPeriod(1);
        g_timerResolutionActive = false;
    }
}

void startAnimationTimer() {
    if (!g_animationMs || g_animationTimerRunning) return;
    g_lastFrame = Clock::now();
    g_timerResolutionActive = timeBeginPeriod(1) == TIMERR_NOERROR;
    g_animationTimerRunning = SetTimer(g_hwnd, IDT_ANIMATION, 16, nullptr) != 0;
    if (!g_animationTimerRunning) {
        stopAnimationTimer();
        g_animation.active = false;
        g_highlightActive = false;
        invalidateBoard();
    }
}

void startHighlights() {
    if (!g_animationMs) return;
    g_highlightElapsed = 0;
    g_highlightActive = true;
    startAnimationTimer();
}

void cancelAnimation() {
    g_animation.active = false;
    g_highlightActive = false;
    stopAnimationTimer();
}

void startMoveAnimation(const std::vector<std::vector<Cell>>& before,
                        const std::string& move, bool dragged) {
    cancelAnimation(); // A newer authoritative position always wins.
    g_animation = makeMoveAnimation(before, g_board, move, dragged, g_animationMs);
    if (g_animation.active) startHighlights();
}

void tickAnimation() {
    auto now = Clock::now();
    double dt = std::chrono::duration<double>(now - g_lastFrame).count();
    g_lastFrame = now;
    if (g_animation.active) {
        g_animation.elapsed += dt;
        if (g_animation.elapsed >= g_animation.duration) g_animation.active = false;
    }
    if (g_highlightActive) {
        g_highlightElapsed += dt;
        if (g_highlightElapsed >= 0.18) g_highlightActive = false;
    }
    invalidateBoard();
    if (!g_animation.active && !g_highlightActive) stopAnimationTimer();
}

// WM_TIMER/WM_PAINT are low priority in Win32. If verbose engine traffic keeps
// the queue busy, advance and present due animation frames between messages.
void serviceAnimationDuringEngineTraffic() {
    if (!g_consolePending.empty() && Clock::now() - g_consoleBatchStart >= std::chrono::milliseconds(40))
        flushConsole();
    if (g_animationTimerRunning && Clock::now() - g_lastFrame >= std::chrono::milliseconds(16)) {
        tickAnimation();
        UpdateWindow(g_hwnd);
    }
}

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
    g_dragArmed = g_dragging = g_dragWaiting = false;
    if (GetCapture() == g_hwnd) ReleaseCapture();
    if (!g_pendingAnimationMove.empty()) {
        startMoveAnimation(g_beforeMove, g_pendingAnimationMove, g_pendingDragged);
        g_pendingAnimationMove.clear();
        g_beforeMove.clear();
    } else {
        cancelAnimation();
    }
}

void parseCheckers(const std::string& line) {
    g_checkers.clear();
    std::istringstream iss(line.substr(std::string("Checkers:").size()));
    std::string sq;
    while (iss >> sq)
        g_checkers.push_back(widen(sq));
    if (!g_checkers.empty()) startHighlights();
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
    if (g_status) {
        SetWindowTextW(g_status, text.c_str());
        // Owner-drawn static controls need an explicit repaint after text changes.
        InvalidateRect(g_status, nullptr, TRUE);
    }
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

std::wstring variantDisplayName(const std::string& variant) {
    return variant == "chess" ? L"Classical Chess" : widen(variant);
}

std::wstring selectedVariant() {
    int sel = static_cast<int>(SendMessageW(g_variant, CB_GETCURSEL, 0, 0));
    if (sel < 0 || sel >= static_cast<int>(g_variantList.size()))
        return L"chess";
    // Keep the display label separate from the identifier Fairy-Stockfish expects.
    return widen(g_variantList[sel]);
}

void populateVariants() {
    // Chess is the always-available built-in, and should be the first choice
    // even when UCI lists variants in a different order.
    auto chess = std::find(g_variantList.begin(), g_variantList.end(), "chess");
    if (chess == g_variantList.end())
        g_variantList.insert(g_variantList.begin(), "chess");
    else if (chess != g_variantList.begin())
        std::rotate(g_variantList.begin(), chess, chess + 1);

    std::wstring previous = g_variantName;
    SendMessageW(g_variant, CB_RESETCONTENT, 0, 0);
    int select = -1;
    for (int i = 0; i < static_cast<int>(g_variantList.size()); ++i) {
        std::wstring label = variantDisplayName(g_variantList[i]);
        SendMessageW(g_variant, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
        if (widen(g_variantList[i]) == previous)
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
    if (select < 0)
        select = 0;
    SendMessageW(g_variant, CB_SETCURSEL, select, 0);
    g_variantName = widen(g_variantList[select]);
    if (g_variantName != previous) clearSpriteCache();
    InvalidateRect(g_variant, nullptr, TRUE);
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
    g_evalCpWhite = 0.0;
    g_evalMateWhite = 0;
    g_evalValid = false;
    g_evalIsMate = false;
    g_awaitingPerft = true;
    g_gameOver = false;
    g_selected = -1;
    g_dropPiece.clear();
    updateLastMove();
    updateMoveList();
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

void doNewGame() {
    cancelAnimation();
    g_pendingAnimationMove.clear(); g_beforeMove.clear();
    g_dragWaiting = g_dragging = g_dragArmed = false;
    if (GetCapture() == g_hwnd) ReleaseCapture();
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
    sendEngine("setoption name UCI_Variant value " + narrow(g_variantName));
    refreshPosition();
    setStatus(L"New game: " + g_variantName);
}

void requestNewGame() {
    if (!g_engineReady)
        return;
    std::wstring selected = selectedVariant();
    if (g_variantName != selected) clearSpriteCache();
    g_variantName = selected;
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
    cancelAnimation();
    g_pendingAnimationMove.clear(); g_beforeMove.clear();
    g_dragWaiting = g_dragging = g_dragArmed = false;
    if (GetCapture() == g_hwnd) ReleaseCapture();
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
    cancelAnimation();
    g_beforeMove = g_board;
    g_pendingAnimationMove = move;
    g_pendingDragged = g_applyDragged;
    g_moves.push_back(move);
    g_gameOver = false;
    refreshPosition();
}

bool chooseAndApplyMove(const std::vector<std::string>& candidates, int x, int y) {
    if (candidates.empty())
        return false;
    if (candidates.size() == 1) {
        applyMove(candidates[0]);
        return true;
    }

    HMENU menu = CreatePopupMenu();
    for (size_t i = 0; i < candidates.size(); ++i)
        AppendMenuW(menu, MF_STRING, i + 1, widen(candidates[i]).c_str());

    POINT pt = {x, y};
    ClientToScreen(g_hwnd, &pt);
    int choice = TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD, pt.x, pt.y, 0,
                                g_hwnd, nullptr);
    DestroyMenu(menu);
    if (choice > 0 && choice <= static_cast<int>(candidates.size())) {
        applyMove(candidates[choice - 1]);
        return true;
    }
    return false;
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

// Build the overlay in one pass rather than scanning every legal move once per
// board square on every animation frame (especially costly for pocket drops).
std::vector<unsigned char> legalDestinations() {
    std::vector<unsigned char> targets(static_cast<size_t>(g_files * g_ranks), 0);
    if (g_dropPiece.empty() && g_selected < 0) return targets;
    std::string prefix = g_dropPiece.empty() ? "" : dropPrefix(g_dropPiece[0]) + "@";
    for (const auto& move : g_legalMoves) {
        size_t pos = 0; int fromFile, fromRank, file, rank;
        if (!prefix.empty()) {
            if (move.rfind(prefix, 0) != 0) continue;
            pos = prefix.size();
        } else {
            if (move.find('@') != std::string::npos ||
                !animationSquare(move, pos, g_files, g_ranks, fromFile, fromRank) ||
                fromRank * g_files + fromFile != g_selected) continue;
        }
        if (animationSquare(move, pos, g_files, g_ranks, file, rank))
            targets[rank * g_files + file] = 1;
    }
    return targets;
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
            startHighlights();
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

void beginDrag(int x, int y) {
    if (!g_engineReady || g_gameOver || g_awaitingPerft || g_engineThinking ||
        !humanControlsSide() || !g_dropPiece.empty()) {
        handleBoardClick(x, y);
        return;
    }
    int file, rank;
    if (!squareFromPoint(x, y, file, rank) || !hasAnyMoveFrom(squareName(file, rank)) ||
        rank >= static_cast<int>(g_board.size()) || file >= static_cast<int>(g_board[rank].size())) {
        handleBoardClick(x, y);
        return;
    }
    g_dragSource = rank * g_files + file;
    g_dragCell = g_board[rank][file];
    g_pressX = g_dragX = x; g_pressY = g_dragY = y;
    g_dragArmed = true; g_dragging = false;
    SetCapture(g_hwnd);
}

void moveDrag(int x, int y) {
    if (!g_dragArmed) return;
    if (!g_dragging && (std::abs(x - g_pressX) >= GetSystemMetrics(SM_CXDRAG) / 2 ||
                        std::abs(y - g_pressY) >= GetSystemMetrics(SM_CYDRAG) / 2)) {
        cancelAnimation();
        g_dragging = true;
        g_selected = g_dragSource;
        startHighlights();
    }
    if (g_dragging) {
        // Invalidate both old and new sprite positions, even outside the board.
        RECT oldRect = {g_dragX - g_square, g_dragY - g_square, g_dragX + g_square, g_dragY + g_square};
        InvalidateRect(g_hwnd, &oldRect, FALSE);
        g_dragX = x; g_dragY = y;
        RECT newRect = {x - g_square, y - g_square, x + g_square, y + g_square};
        InvalidateRect(g_hwnd, &newRect, FALSE);
    }
}

void returnDraggedPiece() {
    g_dragWaiting = false;
    if (g_animationMs && g_dragSource >= 0) {
        cancelAnimation();
        g_animation = BoardAnimation();
        g_animation.active = true;
        g_animation.returning = true;
        g_animation.piece = g_dragCell;
        g_animation.fromFile = g_animation.toFile = g_dragSource % g_files;
        g_animation.fromRank = g_animation.toRank = g_dragSource / g_files;
        g_animation.startX = g_dragX; g_animation.startY = g_dragY;
        g_animation.duration = g_animationMs / 1000.0;
        startAnimationTimer();
    }
    InvalidateRect(g_hwnd, nullptr, FALSE);
}

void endDrag(int x, int y) {
    if (!g_dragArmed) return;
    bool wasDragging = g_dragging;
    g_dragArmed = g_dragging = false;
    if (GetCapture() == g_hwnd) ReleaseCapture();
    if (!wasDragging) { handleBoardClick(x, y); return; }
    g_dragX = x; g_dragY = y;
    int file, rank;
    std::vector<std::string> candidates;
    if (squareFromPoint(x, y, file, rank)) {
        std::string from = squareName(g_dragSource % g_files, g_dragSource / g_files);
        std::string to = squareName(file, rank);
        for (const auto& move : g_legalMoves) {
            if (move.find('@') != std::string::npos) continue;
            size_t pos = 0; std::string f, t;
            if (parseSquareToken(move, pos, f) && parseSquareToken(move, pos, t) &&
                f == from && t == to) candidates.push_back(move);
        }
    }
    // Keep the lifted piece visible until the engine supplies the new FEN.
    g_dragWaiting = true;
    g_applyDragged = true;
    bool applied = chooseAndApplyMove(candidates, x, y);
    g_applyDragged = false;
    if (!applied) returnDraggedPiece();
    else invalidateBoard();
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
                0, L"BUTTON", label.c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                0, 0, 56, 30, g_hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id++)),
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
            g_engineReady = true;
            doNewGame();
        } else if (!g_started) {
            if (!g_variantsFile.empty())
                sendEngine("setoption name VariantPath value " + g_variantsFile);
            if (!g_evalFile.empty())
                sendEngine("setoption name EvalFile value " + g_evalFile);
            sendEngine("isready");
        }
        return;
    }
    if (line == "readyok") {
        KillTimer(g_hwnd, IDT_ENGINE_STARTUP);
        if (!g_started) {
            g_started = true;
            if (!g_variantsFile.empty()) {
                // VariantPath updates the engine's option list but does not print
                // it. Request it again only after the initial readyok.
                g_reloading = true;
                sendEngine("uci");
            } else {
                g_engineReady = true;
                doNewGame();
            }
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
                    int cp = std::atoi(value.c_str());
                    g_evalCpWhite = g_whiteToMove ? cp : -cp;
                    g_evalIsMate = false;
                    g_evalValid = true;
                    char buffer[64];
                    std::snprintf(buffer, sizeof(buffer), "%+.2f", g_evalCpWhite / 100.0);
                    score = buffer;
                } else if (type == "mate") {
                    int mate = std::atoi(value.c_str());
                    g_evalMateWhite = g_whiteToMove ? mate : -mate;
                    g_evalIsMate = true;
                    g_evalValid = true;
                    score = "mate " + std::to_string(g_evalMateWhite);
                }
                RECT evalArea = g_evalBarRect;
                InflateRect(&evalArea, 30, 30);
                InvalidateRect(g_hwnd, &evalArea, FALSE);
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
void clearSpriteCache() {
    GdiFlush();
    for (auto& entry : g_spriteCache) {
        for (auto& frame : entry.second.sizes) {
            SpriteSurface& sprite = frame.second;
            SelectObject(sprite.dc, sprite.previous);
            DeleteObject(sprite.bitmap);
            DeleteDC(sprite.dc);
        }
    }
    g_spriteCache.clear();
}

void ensureFonts(int square) {
    if (g_letterFont && g_fontSquare == square) return;
    clearSpriteCache();
    if (g_letterFont) DeleteObject(g_letterFont);
    if (g_coordFont) DeleteObject(g_coordFont);
    g_letterFont = CreateFontW(-std::max(12, square / 2), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                               DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                               CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_coordFont = CreateFontW(-std::max(10, square / 6), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                              DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                              CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_fontSquare = square;
}

// A labeled badge remains available for exotic custom pieces or missing art.
// Standard and supported variant pieces never use a font glyph as artwork.
void drawCell(HDC dc, const Cell& cell, const RECT& rect, int square) {
    if (cell.empty) return;
    if (cell.wall) {
        HBRUSH brush = CreateSolidBrush(RGB(85, 85, 85));
        FillRect(dc, &rect, brush);
        DeleteObject(brush);
        return;
    }
    int inset = std::max(2, square / 8);
    HBRUSH brush = CreateSolidBrush(cell.white ? RGB(245, 240, 224) : RGB(48, 55, 64));
    HPEN pen = CreatePen(PS_SOLID, std::max(1, square / 35), cell.white ? RGB(55, 57, 61) : RGB(230, 225, 211));
    HGDIOBJ oldBrush = SelectObject(dc, brush), oldPen = SelectObject(dc, pen);
    Ellipse(dc, rect.left + inset, rect.top + inset, rect.right - inset, rect.bottom - inset);
    SelectObject(dc, oldBrush); SelectObject(dc, oldPen);
    DeleteObject(brush); DeleteObject(pen);
    HGDIOBJ oldFont = SelectObject(dc, g_letterFont);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, cell.white ? RGB(35, 38, 42) : RGB(245, 240, 224));
    std::wstring text(1, std::towupper(cell.ch));
    RECT label = rect;
    DrawTextW(dc, text.c_str(), -1, &label, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, oldFont);
    if (cell.promoted) {
        int radius = std::max(3, square / 12);
        HBRUSH marker = CreateSolidBrush(RGB(220, 40, 40));
        HGDIOBJ previousBrush = SelectObject(dc, marker);
        HGDIOBJ previousPen = SelectObject(dc, GetStockObject(NULL_PEN));
        Ellipse(dc, rect.right - 2 * radius - 2, rect.top + 2,
                rect.right - 2, rect.top + 2 * radius + 2);
        SelectObject(dc, previousPen);
        SelectObject(dc, previousBrush);
        DeleteObject(marker);
    }
}

COLORREF blendColor(COLORREF a, COLORREF b, double t) {
    t = std::max(0.0, std::min(1.0, t));
    auto channel = [t](int x, int y) { return static_cast<int>(x + (y - x) * t); };
    return RGB(channel(GetRValue(a), GetRValue(b)), channel(GetGValue(a), GetGValue(b)),
               channel(GetBValue(a), GetBValue(b)));
}

POINT squareCenter(int file, int rank) {
    int col = g_flipped ? g_files - 1 - file : file;
    int row = g_flipped ? rank : g_ranks - 1 - rank;
    return {g_boardRect.left + col * g_square + g_square / 2,
            g_boardRect.top + row * g_square + g_square / 2};
}

// Rasterize each image into a set of premultiplied sizes once per square size,
// variant and orientation. AlphaBlend is then always 1:1, even during scaling
// animations: no image decoding or stretching takes place in a frame.
SpriteSet* spriteFor(HDC dc, const Cell& cell) {
    if (!g_gdiPlusReady) return nullptr;
    auto key = std::make_tuple(g_square, cell.ch, cell.white, cell.promoted, g_variantName, g_flipped);
    auto found = g_spriteCache.find(key);
    if (found != g_spriteCache.end()) return &found->second;
    PieceAsset asset = pieceAsset(g_variantName, cell.ch, cell.white, cell.promoted, g_flipped);
    std::unique_ptr<Gdiplus::Bitmap> source;
    if (!asset.path.empty()) {
        std::wstring path = moduleDirectory() + L"\\assets\\pieces\\" + g_pieceTheme + L"\\" + asset.path;
        std::replace(path.begin(), path.end(), L'/', L'\\');
        source.reset(new Gdiplus::Bitmap(path.c_str()));
        if (source->GetLastStatus() != Gdiplus::Ok || !source->GetWidth() || !source->GetHeight()) {
            appendConsole(L"Piece image unavailable; using a badge: " + path);
            source.reset();
        }
    }
    std::vector<int> sizes = {g_square};
    for (int i = 0; i <= 16; ++i)
        sizes.push_back(std::max(1, static_cast<int>(g_square * (0.6 + i * 0.03) + 0.5)));
    std::sort(sizes.begin(), sizes.end());
    sizes.erase(std::unique(sizes.begin(), sizes.end()), sizes.end());
    SpriteSet set;
    for (int size : sizes) {
        Gdiplus::Bitmap scaled(size, size, PixelFormat32bppPARGB);
        if (scaled.GetLastStatus() != Gdiplus::Ok) continue;
        {
            Gdiplus::Graphics graphics(&scaled);
            if (graphics.GetLastStatus() != Gdiplus::Ok) continue;
            graphics.Clear(Gdiplus::Color(0, 0, 0, 0));
            graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
            graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
            if (source) {
                graphics.DrawImage(source.get(), Gdiplus::Rect(0, 0, size, size), 0, 0,
                                   source->GetWidth(), source->GetHeight(), Gdiplus::UnitPixel);
            } else {
                Gdiplus::Color fill = cell.white ? Gdiplus::Color(255, 245, 240, 224) : Gdiplus::Color(255, 48, 55, 64);
                Gdiplus::Color ink = cell.white ? Gdiplus::Color(255, 35, 38, 42) : Gdiplus::Color(255, 245, 240, 224);
                Gdiplus::SolidBrush background(fill), textBrush(ink);
                Gdiplus::Pen outline(ink, std::max(1.0f, size / 35.0f));
                Gdiplus::RectF badge(size * 0.12f, size * 0.12f, size * 0.76f, size * 0.76f);
                graphics.FillEllipse(&background, badge);
                graphics.DrawEllipse(&outline, badge);
                Gdiplus::FontFamily family(L"Segoe UI");
                Gdiplus::Font font(&family, size * 0.52f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
                Gdiplus::StringFormat format;
                format.SetAlignment(Gdiplus::StringAlignmentCenter);
                format.SetLineAlignment(Gdiplus::StringAlignmentCenter);
                std::wstring text(1, std::towupper(cell.ch));
                Gdiplus::RectF box(0, 0, static_cast<Gdiplus::REAL>(size), static_cast<Gdiplus::REAL>(size));
                graphics.DrawString(text.c_str(), 1, &font, box, &format, &textBrush);
            }
            if (cell.promoted && (!asset.showsPromotion || !source)) {
                Gdiplus::SolidBrush marker(Gdiplus::Color(255, 220, 40, 40));
                float d = std::max(6.0f, size * 0.16f);
                graphics.FillEllipse(&marker, size - d - 2.0f, 2.0f, d, d);
            }
            graphics.Flush(Gdiplus::FlushIntentionSync);
        } // Graphics must be destroyed before locking the bitmap.
        Gdiplus::BitmapData data = {};
        Gdiplus::Rect area(0, 0, size, size);
        if (scaled.LockBits(&area, Gdiplus::ImageLockModeRead, PixelFormat32bppPARGB, &data) != Gdiplus::Ok) continue;
        BITMAPINFO info = {};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = size;
        info.bmiHeader.biHeight = -size;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        void* pixels = nullptr;
        HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
        HDC spriteDC = CreateCompatibleDC(dc);
        if (!bitmap || !spriteDC || !pixels) {
            if (bitmap) DeleteObject(bitmap);
            if (spriteDC) DeleteDC(spriteDC);
            scaled.UnlockBits(&data);
            continue;
        }
        for (int y = 0; y < size; ++y)
            std::memcpy(static_cast<unsigned char*>(pixels) + y * size * 4,
                        static_cast<const unsigned char*>(data.Scan0) + y * data.Stride, size * 4);
        scaled.UnlockBits(&data);
        HGDIOBJ previous = SelectObject(spriteDC, bitmap);
        set.sizes.emplace(size, SpriteSurface{spriteDC, bitmap, previous});
    }
    if (set.sizes.empty()) return nullptr;
    return &g_spriteCache.emplace(key, std::move(set)).first->second;
}

void drawSprite(HDC dc, const Cell& cell, double x, double y, double scale, double opacity) {
    if (cell.empty || opacity <= 0.0) return;
    SpriteSet* set = spriteFor(dc, cell);
    if (!set) {
        RECT fallback = {static_cast<LONG>(x - g_square / 2), static_cast<LONG>(y - g_square / 2),
                         static_cast<LONG>(x + g_square / 2), static_cast<LONG>(y + g_square / 2)};
        drawCell(dc, cell, fallback, g_square);
        return;
    }
    int wanted = std::max(1, static_cast<int>(g_square * scale + 0.5));
    auto frame = set->sizes.lower_bound(wanted);
    if (frame == set->sizes.end()) --frame;
    else if (frame != set->sizes.begin()) {
        auto previous = std::prev(frame);
        if (wanted - previous->first < frame->first - wanted) frame = previous;
    }
    int size = frame->first;
    BYTE alpha = static_cast<BYTE>(std::max(0.0, std::min(1.0, opacity)) * 255.0);
    BLENDFUNCTION blend = {AC_SRC_OVER, 0, alpha, AC_SRC_ALPHA};
    AlphaBlend(dc, static_cast<int>(x - size / 2.0), static_cast<int>(y - size / 2.0),
               size, size, frame->second.dc, 0, 0, size, size, blend);
}

void drawBoard(HDC dc) {
    if (g_board.empty() || g_files <= 0 || g_ranks <= 0)
        return;

    ensureFonts(g_square);
    int square = g_square;
    const auto legalTargets = legalDestinations();

    RECT border = g_boardRect;
    InflateRect(&border, 3, 3);
    HBRUSH borderBrush = CreateSolidBrush(THEME_BORDER);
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
            COLORREF color = dark ? RGB(56, 76, 83) : RGB(188, 204, 195);
            std::string name = squareName(file, rank);

            if (widen(name) == g_lastFrom || widen(name) == g_lastTo) {
                double amount = g_highlightActive ? easeOut(g_highlightElapsed / 0.18) : 1.0;
                color = blendColor(color, dark ? RGB(104, 129, 82) : RGB(201, 216, 133), amount);
            }
            if (g_selected == rank * g_files + file)
                color = RGB(91, 177, 166);

            HBRUSH brush = CreateSolidBrush(color);
            FillRect(dc, &cellRect, brush);
            DeleteObject(brush);

            bool checkedKing = !g_checkers.empty() && !g_board[rank][file].empty &&
                g_board[rank][file].white == g_whiteToMove && std::towupper(g_board[rank][file].ch) == L'K';
            if (isCheckerSquare(name) || checkedKing) {
                double amount = g_highlightActive ? easeOut(g_highlightElapsed / 0.18) : 1.0;
                HPEN pen = CreatePen(PS_SOLID, 3, blendColor(color, RGB(220, 40, 40), amount));
                HGDIOBJ oldPen = SelectObject(dc, pen);
                HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
                Rectangle(dc, cellRect.left + 1, cellRect.top + 1, cellRect.right - 1, cellRect.bottom - 1);
                SelectObject(dc, oldBrush);
                SelectObject(dc, oldPen);
                DeleteObject(pen);
            }

            if (legalTargets[rank * g_files + file]) {
                double amount = g_highlightActive ? easeOut(g_highlightElapsed / 0.18) : 1.0;
                int radius = std::max(1, static_cast<int>(std::max(4, square / 8) * amount));
                int cx = (cellRect.left + cellRect.right) / 2;
                int cy = (cellRect.top + cellRect.bottom) / 2;
                HBRUSH dot = CreateSolidBrush(RGB(51, 155, 128));
                HGDIOBJ oldBrush = SelectObject(dc, dot);
                HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
                Ellipse(dc, cx - radius, cy - radius, cx + radius, cy + radius);
                SelectObject(dc, oldPen);
                SelectObject(dc, oldBrush);
                DeleteObject(dot);
            }

            bool hidden = (g_dragging || g_dragWaiting) && rank * g_files + file == g_dragSource;
            if (g_animation.active) {
                if (g_animation.returning)
                    hidden = hidden || (file == g_animation.fromFile && rank == g_animation.fromRank);
                else {
                    if (!g_animation.dragged || g_animation.promotion || g_animation.drop)
                        hidden = hidden || (file == g_animation.toFile && rank == g_animation.toRank);
                    if (g_animation.rookMoves)
                        hidden = hidden || (file == g_animation.rookToFile && rank == g_animation.rookToRank);
                }
            }
            if (!hidden && rank < static_cast<int>(g_board.size()) && file < static_cast<int>(g_board[rank].size())) {
                const Cell& cell = g_board[rank][file];
                if (cell.wall) drawCell(dc, cell, cellRect, square);
                else if (!cell.empty) {
                    if (spriteFor(dc, cell))
                        drawSprite(dc, cell, (cellRect.left + cellRect.right) / 2.0,
                                   (cellRect.top + cellRect.bottom) / 2.0, 1.0, 1.0);
                    else drawCell(dc, cell, cellRect, square);
                }
            }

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
    if (g_animation.active) {
        double t = easeOut(g_animation.elapsed / g_animation.duration);
        for (const auto& capture : g_animation.captures) {
            POINT p = squareCenter(capture.file, capture.rank);
            drawSprite(dc, capture.cell, p.x, p.y, 1.0 - 0.25 * t, 1.0 - t);
        }
        if (g_animation.rookMoves) {
            POINT from = squareCenter(g_animation.rookFromFile, g_animation.rookFromRank);
            POINT to = squareCenter(g_animation.rookToFile, g_animation.rookToRank);
            drawSprite(dc, g_animation.rook, from.x + (to.x - from.x) * t,
                       from.y + (to.y - from.y) * t, 1.0, 1.0);
        }
        POINT target = squareCenter(g_animation.toFile, g_animation.toRank);
        if (g_animation.returning) {
            drawSprite(dc, g_animation.piece,
                       g_animation.startX + (target.x - g_animation.startX) * t,
                       g_animation.startY + (target.y - g_animation.startY) * t,
                       1.08 - 0.08 * t, 1.0);
        } else if (g_animation.drop) {
            drawSprite(dc, g_animation.result, target.x, target.y, 0.6 + 0.4 * t, t);
        } else if (!g_animation.dragged || g_animation.promotion) {
            POINT from = squareCenter(g_animation.fromFile, g_animation.fromRank);
            double x = g_animation.dragged ? target.x : from.x + (target.x - from.x) * t;
            double y = g_animation.dragged ? target.y : from.y + (target.y - from.y) * t;
            double reveal = g_animation.promotion ? easeOut(std::max(0.0, (t - 0.55) / 0.45)) : 0.0;
            drawSprite(dc, g_animation.piece, x, y, 1.0, 1.0 - reveal);
            if (g_animation.promotion)
                drawSprite(dc, g_animation.result, x, y, 0.7 + 0.3 * reveal, reveal);
        }
    }
    if (g_dragging || g_dragWaiting)
        drawSprite(dc, g_dragCell, g_dragX, g_dragY, 1.08, 1.0);
}

void drawRoundedSurface(HDC dc, const RECT& rect, COLORREF fill, COLORREF outline, int radius = 8) {
    HBRUSH brush = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, outline);
    HGDIOBJ oldBrush = SelectObject(dc, brush);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    RoundRect(dc, rect.left, rect.top, rect.right, rect.bottom, radius, radius);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(brush);
    DeleteObject(pen);
}

std::wstring evaluationLabel() {
    if (!g_evalValid)
        return L"--";
    if (g_evalIsMate) {
        if (g_evalMateWhite > 0)
            return L"M" + std::to_wstring(g_evalMateWhite);
        if (g_evalMateWhite < 0)
            return L"-M" + std::to_wstring(-g_evalMateWhite);
        return L"M0";
    }

    char value[32];
    std::snprintf(value, sizeof(value), "%+.2f", g_evalCpWhite / 100.0);
    return widen(value);
}

void drawEvaluationBar(HDC dc) {
    if (g_evalBarRect.right <= g_evalBarRect.left || g_evalBarRect.bottom <= g_evalBarRect.top)
        return;

    double whiteShare = 0.5;
    if (g_evalValid) {
        if (g_evalIsMate)
            whiteShare = g_evalMateWhite > 0 ? 1.0 : g_evalMateWhite < 0 ? 0.0 : 0.5;
        else
            whiteShare = 0.5 + 0.5 * std::tanh(g_evalCpWhite / 400.0);
    }

    RECT inner = g_evalBarRect;
    InflateRect(&inner, -2, -2);
    HBRUSH blackBrush = CreateSolidBrush(RGB(31, 38, 48));
    FillRect(dc, &inner, blackBrush);
    DeleteObject(blackBrush);

    int fillHeight = static_cast<int>((inner.bottom - inner.top) * whiteShare + 0.5);
    if (fillHeight > 0) {
        RECT whitePart = {inner.left, inner.top, inner.right, inner.top + fillHeight};
        HBRUSH whiteBrush = CreateSolidBrush(RGB(224, 230, 229));
        FillRect(dc, &whitePart, whiteBrush);
        DeleteObject(whiteBrush);
    }

    HPEN borderPen = CreatePen(PS_SOLID, 1, THEME_BORDER);
    HGDIOBJ oldPen = SelectObject(dc, borderPen);
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    RoundRect(dc, g_evalBarRect.left, g_evalBarRect.top,
              g_evalBarRect.right, g_evalBarRect.bottom, 6, 6);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(borderPen);

    RECT label = {g_evalBarRect.left - 25, g_evalBarRect.top - 24,
                  g_evalBarRect.right + 25, g_evalBarRect.top - 3};
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, THEME_TEXT);
    HGDIOBJ oldFont = SelectObject(dc, g_moveFont);
    std::wstring text = evaluationLabel();
    DrawTextW(dc, text.c_str(), -1, &label,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, oldFont);
}

std::wstring controlText(HWND hwnd) {
    int length = GetWindowTextLengthW(hwnd);
    std::wstring text(static_cast<size_t>(std::max(0, length)) + 1, L'\0');
    GetWindowTextW(hwnd, text.data(), length + 1);
    text.resize(static_cast<size_t>(std::max(0, length)));
    return text;
}

void drawOwnerItem(const DRAWITEMSTRUCT* item) {
    if (!item || !item->hwndItem)
        return;
    HDC dc = item->hDC;
    RECT rect = item->rcItem;
    int id = GetDlgCtrlID(item->hwndItem);

    if (id == IDC_STATUS) {
        FillRect(dc, &rect, g_surfaceBrush);
        HPEN pen = CreatePen(PS_SOLID, 1, THEME_BORDER);
        HGDIOBJ oldPen = SelectObject(dc, pen);
        HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
        Rectangle(dc, rect.left, rect.top, rect.right, rect.bottom);
        SelectObject(dc, oldBrush);
        SelectObject(dc, oldPen);
        DeleteObject(pen);

        int diameter = 8;
        int cy = (rect.top + rect.bottom) / 2;
        HBRUSH dot = CreateSolidBrush(g_engineReady ? THEME_ACCENT : RGB(220, 165, 83));
        HGDIOBJ old = SelectObject(dc, dot);
        Ellipse(dc, rect.left + 13, cy - diameter / 2, rect.left + 13 + diameter,
                cy + diameter / 2);
        SelectObject(dc, old);
        DeleteObject(dot);

        RECT textRect = rect;
        textRect.left += 34;
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, THEME_TEXT);
        HGDIOBJ oldFont = SelectObject(dc, g_uiFont);
        std::wstring text = controlText(item->hwndItem);
        DrawTextW(dc, text.c_str(), -1, &textRect,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        SelectObject(dc, oldFont);
        return;
    }

    if (id == IDC_MOVE_LIST) {
        if (item->itemID == static_cast<UINT>(-1)) {
            FillRect(dc, &rect, g_surfaceBrush);
            return;
        }
        bool selected = (item->itemState & ODS_SELECTED) != 0;
        COLORREF fill = selected ? RGB(38, 77, 81) : THEME_SURFACE;
        HBRUSH brush = CreateSolidBrush(fill);
        FillRect(dc, &rect, brush);
        DeleteObject(brush);

        if (selected) {
            RECT stripe = {rect.left, rect.top + 5, rect.left + 3, rect.bottom - 5};
            HBRUSH accent = CreateSolidBrush(THEME_ACCENT);
            FillRect(dc, &stripe, accent);
            DeleteObject(accent);
        }
        int length = static_cast<int>(SendMessageW(item->hwndItem, LB_GETTEXTLEN, item->itemID, 0));
        std::wstring text(static_cast<size_t>(std::max(0, length)) + 1, L'\0');
        SendMessageW(item->hwndItem, LB_GETTEXT, item->itemID,
                     reinterpret_cast<LPARAM>(text.data()));
        text.resize(static_cast<size_t>(std::max(0, length)));
        RECT textRect = rect;
        textRect.left += 14;
        textRect.right -= 8;
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, selected ? THEME_ACCENT : THEME_TEXT);
        HGDIOBJ oldFont = SelectObject(dc, g_moveFont);
        DrawTextW(dc, text.c_str(), -1, &textRect,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        SelectObject(dc, oldFont);
        return;
    }

    if (id == IDC_VARIANT || id == IDC_MODE) {
        bool disabled = (item->itemState & ODS_DISABLED) != 0;
        bool selected = (item->itemState & ODS_SELECTED) != 0;
        COLORREF fill = selected ? RGB(45, 61, 75) : THEME_INPUT;
        HBRUSH brush = CreateSolidBrush(fill);
        FillRect(dc, &rect, brush);
        DeleteObject(brush);

        UINT comboIndex = item->itemID;
        if (comboIndex == static_cast<UINT>(-1))
            comboIndex = static_cast<UINT>(SendMessageW(item->hwndItem, CB_GETCURSEL, 0, 0));
        if (comboIndex != static_cast<UINT>(-1)) {
            int length = static_cast<int>(SendMessageW(item->hwndItem, CB_GETLBTEXTLEN,
                                                       comboIndex, 0));
            std::wstring text(static_cast<size_t>(std::max(0, length)) + 1, L'\0');
            SendMessageW(item->hwndItem, CB_GETLBTEXT, comboIndex,
                         reinterpret_cast<LPARAM>(text.data()));
            text.resize(static_cast<size_t>(std::max(0, length)));
            RECT textRect = rect;
            textRect.left += 12;
            textRect.right -= 28;
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, disabled ? THEME_MUTED : THEME_TEXT);
            HGDIOBJ oldFont = SelectObject(dc, g_uiFont);
            DrawTextW(dc, text.c_str(), -1, &textRect,
                      DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
            SelectObject(dc, oldFont);
        }

        // A compact custom chevron replaces the native combo-box arrow.
        if (item->itemID == static_cast<UINT>(-1) || (item->itemState & ODS_COMBOBOXEDIT)) {
            int cx = rect.right - 15;
            int cy = (rect.top + rect.bottom) / 2;
            HPEN pen = CreatePen(PS_SOLID, 2, THEME_MUTED);
            HGDIOBJ oldPen = SelectObject(dc, pen);
            MoveToEx(dc, cx - 4, cy - 2, nullptr);
            LineTo(dc, cx, cy + 2);
            LineTo(dc, cx + 4, cy - 2);
            SelectObject(dc, oldPen);
            DeleteObject(pen);
        }
        return;
    }

    bool primary = id == IDC_NEW || id == IDC_ENGINE_MOVE || id == IDC_MOVE_PLAY;
    bool disabled = (item->itemState & ODS_DISABLED) != 0;
    bool pressed = (item->itemState & ODS_SELECTED) != 0;
    bool hot = (item->itemState & ODS_HOTLIGHT) != 0;
    COLORREF fill = primary ? (pressed ? THEME_ACCENT_DARK : THEME_ACCENT)
                            : (pressed ? RGB(44, 59, 72) : hot ? RGB(39, 52, 66) : THEME_SURFACE);
    COLORREF outline = primary ? THEME_ACCENT : THEME_BORDER;
    if (disabled) {
        fill = RGB(37, 45, 55);
        outline = RGB(45, 54, 64);
    }
    InflateRect(&rect, -2, -2);
    drawRoundedSurface(dc, rect, fill, outline, 9);

    std::wstring text = controlText(item->hwndItem);
    RECT textRect = rect;
    textRect.left += 5;
    textRect.right -= 5;
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, disabled ? THEME_MUTED : primary ? THEME_BACKGROUND : THEME_TEXT);
    HGDIOBJ oldFont = SelectObject(dc, g_uiFont);
    DrawTextW(dc, text.c_str(), -1, &textRect,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    SelectObject(dc, oldFont);
}

void onPaint() {
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(g_hwnd, &ps);
    RECT client;
    GetClientRect(g_hwnd, &client);

    if (client.right <= 0 || client.bottom <= 0) { EndPaint(g_hwnd, &ps); return; }
    if (!g_backDC || g_backWidth != client.right || g_backHeight != client.bottom) {
        if (g_backDC) {
            SelectObject(g_backDC, g_backOldBitmap);
            DeleteObject(g_backBitmap);
            DeleteDC(g_backDC);
        }
        g_backDC = CreateCompatibleDC(hdc);
        g_backBitmap = CreateCompatibleBitmap(hdc, client.right, client.bottom);
        if (!g_backDC || !g_backBitmap) {
            if (g_backBitmap) DeleteObject(g_backBitmap);
            if (g_backDC) DeleteDC(g_backDC);
            g_backDC = nullptr; g_backBitmap = nullptr;
            EndPaint(g_hwnd, &ps); return;
        }
        g_backOldBitmap = SelectObject(g_backDC, g_backBitmap);
        g_backWidth = client.right; g_backHeight = client.bottom;
    }
    HDC memory = g_backDC;
    int saved = SaveDC(memory);
    IntersectClipRect(memory, ps.rcPaint.left, ps.rcPaint.top, ps.rcPaint.right, ps.rcPaint.bottom);
    FillRect(memory, &client, g_backgroundBrush);

    RECT header = {0, 0, client.right, 112};
    HBRUSH headerBrush = CreateSolidBrush(THEME_HEADER);
    FillRect(memory, &header, headerBrush);
    DeleteObject(headerBrush);
    RECT divider = {0, 111, client.right, 113};
    HBRUSH accentBrush = CreateSolidBrush(THEME_ACCENT_DARK);
    FillRect(memory, &divider, accentBrush);
    DeleteObject(accentBrush);

    const int sidebarWidth = 250;
    RECT sidebar = {client.right - sidebarWidth + 8, 118, client.right - 8, client.bottom - 48};
    drawRoundedSurface(memory, sidebar, THEME_HEADER, THEME_BORDER, 12);

    SetBkMode(memory, TRANSPARENT);
    SetTextColor(memory, THEME_MUTED);
    HGDIOBJ oldFont = SelectObject(memory, g_headingFont);
    RECT boardHeading = {20, 114, client.right - sidebarWidth - 12, 134};
    DrawTextW(memory, L"BOARD  /  POSITION", -1, &boardHeading,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    RECT historyHeading = {client.right - sidebarWidth + 22, 120, client.right - 18, 140};
    DrawTextW(memory, L"MOVE HISTORY", -1, &historyHeading,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    std::wstring plyLabel = std::to_wstring(g_moves.size()) + L" PLY";
    RECT plyRect = {client.right - 88, 120, client.right - 22, 140};
    SetTextColor(memory, THEME_ACCENT);
    DrawTextW(memory, plyLabel.c_str(), -1, &plyRect,
              DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(memory, oldFont);

    if (g_boardRect.right > g_boardRect.left && g_boardRect.bottom > g_boardRect.top) {
        RECT boardPanel = g_boardRect;
        boardPanel.right = g_evalBarRect.right;
        InflateRect(&boardPanel, 10, 10);
        drawRoundedSurface(memory, boardPanel, THEME_HEADER, THEME_BORDER, 12);
    }
    drawBoard(memory);
    drawEvaluationBar(memory);

    RestoreDC(memory, saved);
    BitBlt(hdc, ps.rcPaint.left, ps.rcPaint.top,
           ps.rcPaint.right - ps.rcPaint.left, ps.rcPaint.bottom - ps.rcPaint.top,
           memory, ps.rcPaint.left, ps.rcPaint.top, SRCCOPY);
    EndPaint(g_hwnd, &ps);
}

// ---------------------------------------------------------------------------
// Layout
// ---------------------------------------------------------------------------
void layoutHandButtons() {
    int x = g_handRect.left;
    int y = g_handRect.top;
    for (HWND button : g_handButtons) {
        MoveWindow(button, x, y, 64, 30, TRUE);
        x += 70;
    }
}

void layout() {
    RECT client;
    GetClientRect(g_hwnd, &client);
    int width = client.right;
    int height = client.bottom;
    int consoleHeight = g_consoleVisible ? 180 : 0;
    MoveWindow(g_console, 14, height - 38 - consoleHeight + 36, width - 28, std::max(0, consoleHeight - 40), TRUE);
    MoveWindow(GetDlgItem(g_hwnd, IDC_CONSOLE_CLEAR), width - 94, height - 38 - consoleHeight + 3, 80, 29, TRUE);
    height -= consoleHeight;

    const int statusHeight = 38;
    const int toolbarHeight = 132;
    const int rightWidth = 250;
    int handHeight = g_handButtons.empty() ? 0 : 38;

    MoveWindow(g_status, 14, height - statusHeight + 2, width - 28, statusHeight - 8, TRUE);
    MoveWindow(g_moveList, width - rightWidth + 16, 142,
               rightWidth - 32, height - 142 - statusHeight - 20, TRUE);

    int areaX = 14;
    int areaY = toolbarHeight + handHeight + 10;
    int areaWidth = std::max(100, width - rightWidth - 36);
    int areaHeight = std::max(100, height - toolbarHeight - handHeight - statusHeight - 30);
    const int evalGutter = 28;
    int boardAreaWidth = std::max(80, areaWidth - evalGutter);

    int square = std::min(boardAreaWidth / g_files, areaHeight / g_ranks);
    square = std::max(20, std::min(square, 110));
    g_square = square;

    int boardWidth = square * g_files;
    int boardHeight = square * g_ranks;
    g_boardRect.left = areaX + (boardAreaWidth - boardWidth) / 2;
    g_boardRect.top = areaY + (areaHeight - boardHeight) / 2;
    g_boardRect.right = g_boardRect.left + boardWidth;
    g_boardRect.bottom = g_boardRect.top + boardHeight;
    g_evalBarRect.left = g_boardRect.right + 7;
    g_evalBarRect.top = g_boardRect.top;
    g_evalBarRect.right = g_evalBarRect.left + 14;
    g_evalBarRect.bottom = g_boardRect.bottom;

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
    g_uiFont = CreateFontW(-16, 0, 0, 0, FW_MEDIUM, FALSE, FALSE, FALSE,
                           DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                           CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_headingFont = CreateFontW(-12, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_moveFont = CreateFontW(-15, 0, 0, 0, FW_MEDIUM, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
    g_backgroundBrush = CreateSolidBrush(THEME_BACKGROUND);
    g_headerBrush = CreateSolidBrush(THEME_HEADER);
    g_surfaceBrush = CreateSolidBrush(THEME_SURFACE);
    g_inputBrush = CreateSolidBrush(THEME_INPUT);

    auto makeControl = [&](DWORD exStyle, const wchar_t* cls, const wchar_t* text,
                           DWORD style, int id) {
        HWND control = CreateWindowExW(exStyle, cls, text,
                                       WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10,
                                       hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                       g_inst, nullptr);
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(g_uiFont), TRUE);
        return control;
    };

    g_variantLabel = makeControl(0, L"STATIC", L"VARIANT", SS_LEFT, -1);
    g_variant = makeControl(0, L"COMBOBOX", L"",
                            CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | WS_VSCROLL | WS_TABSTOP,
                            IDC_VARIANT);
    g_modeLabel = makeControl(0, L"STATIC", L"PLAY MODE", SS_LEFT, -1);
    g_mode = makeControl(0, L"COMBOBOX", L"",
                         CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | WS_TABSTOP,
                         IDC_MODE);
    makeControl(0, L"BUTTON", L"New game", BS_OWNERDRAW | WS_TABSTOP, IDC_NEW);
    makeControl(0, L"BUTTON", L"Undo", BS_OWNERDRAW | WS_TABSTOP, IDC_UNDO);
    makeControl(0, L"BUTTON", L"Flip board", BS_OWNERDRAW | WS_TABSTOP, IDC_FLIP);
    makeControl(0, L"BUTTON", L"Engine move", BS_OWNERDRAW | WS_TABSTOP, IDC_ENGINE_MOVE);
    g_moveLabel = makeControl(0, L"STATIC", L"ENTER A MOVE", SS_LEFT, -1);
    g_moveEdit = makeControl(0, L"EDIT", L"", WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, IDC_MOVE_EDIT);
    makeControl(0, L"BUTTON", L"Play", BS_OWNERDRAW | WS_TABSTOP, IDC_MOVE_PLAY);
    g_timeLabel = makeControl(0, L"STATIC", L"THINK TIME · MS", SS_LEFT, -1);
    g_timeEdit = makeControl(0, L"EDIT", L"1000", WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL | ES_NUMBER,
                             IDC_TIME_EDIT);
    makeControl(0, L"BUTTON", L"Load variants...", BS_OWNERDRAW | WS_TABSTOP, IDC_LOAD_VARIANTS);
    g_moveList = makeControl(0, L"LISTBOX", L"",
                             LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | WS_VSCROLL | WS_TABSTOP,
                             IDC_MOVE_LIST);
    makeControl(0, L"BUTTON", L"Console", BS_OWNERDRAW | WS_TABSTOP, IDC_CONSOLE_TOGGLE);
    makeControl(0, L"BUTTON", L"Clear", BS_OWNERDRAW | WS_TABSTOP, IDC_CONSOLE_CLEAR);
    g_console = makeControl(WS_EX_CLIENTEDGE, L"EDIT", L"", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL | WS_TABSTOP, IDC_CONSOLE);
    SendMessageW(g_console, EM_SETLIMITTEXT, 1200000, 0);
    SendMessageW(g_console, WM_SETFONT, reinterpret_cast<WPARAM>(g_moveFont), TRUE);
    g_status = makeControl(0, L"STATIC", L"Connecting to Fairy-Stockfish...", SS_OWNERDRAW, IDC_STATUS);
    SendMessageW(g_variantLabel, WM_SETFONT, reinterpret_cast<WPARAM>(g_headingFont), TRUE);
    SendMessageW(g_modeLabel, WM_SETFONT, reinterpret_cast<WPARAM>(g_headingFont), TRUE);
    SendMessageW(g_moveLabel, WM_SETFONT, reinterpret_cast<WPARAM>(g_headingFont), TRUE);
    SendMessageW(g_timeLabel, WM_SETFONT, reinterpret_cast<WPARAM>(g_headingFont), TRUE);

    const wchar_t* modes[] = {
        L"You play White",
        L"You play Black",
        L"Two players",
        L"Analysis"
    };
    for (const wchar_t* mode : modes)
        SendMessageW(g_mode, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(mode));
    SendMessageW(g_mode, CB_SETCURSEL, 0, 0);
    SendMessageW(g_variant, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), 30);
    SendMessageW(g_variant, CB_SETITEMHEIGHT, 0, 28);
    SendMessageW(g_mode, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), 30);
    SendMessageW(g_mode, CB_SETITEMHEIGHT, 0, 28);
    SendMessageW(g_moveList, LB_SETITEMHEIGHT, 0, 34);

    // Show the built-in chess choice immediately, without waiting for UCI.
    // The list is replaced with the engine's advertised variants after uciok.
    g_variantList = {"chess"};
    g_variantDefault = "chess";
    populateVariants();
}

void layoutToolbar() {
    MoveWindow(g_variantLabel, 12, 9, 200, 15, TRUE);
    MoveWindow(g_variant, 10, 26, 220, 200, TRUE);

    MoveWindow(g_modeLabel, 246, 9, 180, 15, TRUE);
    MoveWindow(g_mode, 244, 26, 190, 200, TRUE);

    MoveWindow(GetDlgItem(g_hwnd, IDC_NEW), 448, 26, 94, 34, TRUE);
    MoveWindow(GetDlgItem(g_hwnd, IDC_UNDO), 550, 26, 76, 34, TRUE);
    MoveWindow(GetDlgItem(g_hwnd, IDC_FLIP), 634, 26, 92, 34, TRUE);
    MoveWindow(GetDlgItem(g_hwnd, IDC_ENGINE_MOVE), 734, 26, 118, 34, TRUE);

    MoveWindow(g_moveLabel, 12, 61, 130, 15, TRUE);
    MoveWindow(g_moveEdit, 10, 78, 128, 28, TRUE);
    MoveWindow(GetDlgItem(g_hwnd, IDC_MOVE_PLAY), 144, 76, 62, 32, TRUE);

    MoveWindow(GetDlgItem(g_hwnd, IDC_CONSOLE_TOGGLE), 490, 76, 100, 32, TRUE);
    MoveWindow(g_timeLabel, 244, 61, 150, 15, TRUE);
    MoveWindow(g_timeEdit, 244, 78, 76, 28, TRUE);
    MoveWindow(GetDlgItem(g_hwnd, IDC_LOAD_VARIANTS), 330, 76, 146, 32, TRUE);
}

void onCommand(WPARAM wParam, LPARAM lParam) {
    int id = LOWORD(wParam);
    int notification = HIWORD(wParam);

    if (id >= IDM_ANIM_OFF && id <= IDM_ANIM_SMOOTH) {
        const int speeds[] = {0, 100, 160, 240};
        g_animationMs = speeds[id - IDM_ANIM_OFF];
        CheckMenuRadioItem(GetSubMenu(GetMenu(g_hwnd), 0), IDM_ANIM_OFF, IDM_ANIM_SMOOTH, id, MF_BYCOMMAND);
        if (!g_animationMs) cancelAnimation();
        invalidateBoard();
    } else if (id == IDC_CONSOLE_TOGGLE && notification == BN_CLICKED) {
        g_consoleVisible = !g_consoleVisible;
        ShowWindow(g_console, g_consoleVisible ? SW_SHOW : SW_HIDE);
        ShowWindow(GetDlgItem(g_hwnd, IDC_CONSOLE_CLEAR), g_consoleVisible ? SW_SHOW : SW_HIDE);
        layout();
    } else if (id == IDC_CONSOLE_CLEAR && notification == BN_CLICKED) {
        g_consolePending.clear();
        KillTimer(g_hwnd, IDT_CONSOLE_FLUSH);
        SetWindowTextW(g_console, L"");
    } else if (id == IDC_NEW && notification == BN_CLICKED) {
        requestNewGame();
    } else if (id == IDC_UNDO && notification == BN_CLICKED) {
        requestUndo();
    } else if (id == IDC_FLIP && notification == BN_CLICKED) {
        g_flipped = !g_flipped;
        clearSpriteCache();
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
        if (!g_engineReady || g_reloading || g_engineThinking || g_awaitingPerft) {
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
            std::string path = narrowPath(file);
            if (path.empty()) {
                setStatus(L"Variant path cannot be encoded for the engine; see Console.");
                appendConsole(L"Variant path cannot be encoded for the engine: " + std::wstring(file));
                return;
            }
            g_engineReady = false;
            g_reloading = true;
            sendEngine("setoption name VariantPath value " + path);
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
        case WM_DRAWITEM:
            drawOwnerItem(reinterpret_cast<const DRAWITEMSTRUCT*>(lParam));
            return TRUE;
        case WM_TIMER:
            if (wParam == IDT_ANIMATION) tickAnimation();
            else if (wParam == IDT_CONSOLE_FLUSH) flushConsole();
            else if (wParam == IDT_ENGINE_PROBE) {
                KillTimer(hwnd, IDT_ENGINE_PROBE);
                if (g_startupPhase == 1 && !g_uciReceived.load()) {
                    appendConsole(L"[diagnostic] no uciok after 2 seconds; queueing one uci retry");
                    sendEngine("uci", true);
                }
            } else if (wParam == IDT_ENGINE_STARTUP && g_startupPhase) {
                KillTimer(hwnd, IDT_ENGINE_STARTUP);
                appendConsole(std::wstring(L"WARNING: 10 seconds waiting for ") + (g_startupPhase == 1 ? L"uciok" : L"readyok") + L". Captured stderr:");
                if (g_stderrLines.empty()) appendConsole(L"(no stderr received)");
                else for (const auto& line : g_stderrLines) appendConsole(L"stderr: " + line);
                setStatus(L"Engine startup is taking longer than expected; see Console.");
            }
            return 0;
        case WM_CTLCOLOREDIT: {
            HDC dc = reinterpret_cast<HDC>(wParam);
            SetTextColor(dc, THEME_TEXT);
            SetBkColor(dc, THEME_INPUT);
            return reinterpret_cast<LRESULT>(g_inputBrush);
        }
        case WM_CTLCOLORSTATIC: {
            HDC dc = reinterpret_cast<HDC>(wParam);
            SetTextColor(dc, THEME_MUTED);
            SetBkColor(dc, THEME_HEADER);
            SetBkMode(dc, TRANSPARENT);
            return reinterpret_cast<LRESULT>(g_headerBrush);
        }
        case WM_CTLCOLORLISTBOX: {
            HDC dc = reinterpret_cast<HDC>(wParam);
            SetTextColor(dc, THEME_TEXT);
            SetBkColor(dc, THEME_SURFACE);
            return reinterpret_cast<LRESULT>(g_surfaceBrush);
        }
        case WM_LBUTTONDOWN:
            beginDrag(static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)));
            return 0;
        case WM_MOUSEMOVE:
            moveDrag(static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)));
            return 0;
        case WM_LBUTTONUP:
            endDrag(static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)));
            return 0;
        case WM_CAPTURECHANGED:
            if (g_dragArmed) {
                bool wasDragging = g_dragging;
                g_dragArmed = g_dragging = false;
                if (wasDragging) returnDraggedPiece();
            }
            return 0;
        case WM_PAINT:
            onPaint();
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_APP_ENGINE_LOG: {
            auto* text = reinterpret_cast<std::wstring*>(lParam);
            appendConsole(*text); delete text;
            serviceAnimationDuringEngineTraffic();
            return 0;
        }
        case WM_APP_ENGINE_LAUNCHED:
            g_startupPhase = 1;
            SetTimer(hwnd, IDT_ENGINE_STARTUP, 10000, nullptr);
            SetTimer(hwnd, IDT_ENGINE_PROBE, 2000, nullptr);
            return 0;
        case WM_APP_ENGINE_FAILED:
            KillTimer(hwnd, IDT_ENGINE_STARTUP);
            KillTimer(hwnd, IDT_ENGINE_PROBE);
            g_startupPhase = 0;
            setStatus(L"Engine launch failed; see Console.");
            return 0;
        case WM_APP_ENGINE_LINE: {
            auto* line = reinterpret_cast<EngineLine*>(lParam);
            appendConsole(std::wstring(line->error ? L"<< stderr: " : L"<< ") + widen(line->text));
            appendConsole(std::wstring(line->error ? L"[stderr line " : L"[stdout line ") +
                          std::to_wstring(line->raw.size()) + L" bytes] " + escapeBytes(line->raw));
            if (line->error) {
                g_stderrLines.push_back(widen(line->text));
                if (g_stderrLines.size() > 200) g_stderrLines.erase(g_stderrLines.begin());
            } else {
                bool duplicateUci = line->text == "uciok" && g_startupPhase == 2;
                if (line->text == "uciok" && g_startupPhase == 1) {
                    KillTimer(hwnd, IDT_ENGINE_PROBE);
                    g_uciTime = line->time;
                    auto ms = std::chrono::duration<double, std::milli>(g_uciTime - g_spawnTime).count();
                    wchar_t timing[128]; swprintf(timing, 128, L"spawn -> uciok: %.3f ms", ms);
                    appendConsole(timing);
                    g_startupPhase = 2;
                    SetTimer(hwnd, IDT_ENGINE_STARTUP, 10000, nullptr);
                } else if (line->text == "readyok" && g_startupPhase == 2) {
                    auto ms = std::chrono::duration<double, std::milli>(line->time - g_uciTime).count();
                    auto total = std::chrono::duration<double, std::milli>(line->time - g_spawnTime).count();
                    wchar_t timing[160]; swprintf(timing, 160, L"uciok -> readyok: %.3f ms; spawn -> readyok: %.3f ms", ms, total);
                    appendConsole(timing);
                    g_startupPhase = 0;
                }
                if (duplicateUci)
                    appendConsole(L"[diagnostic] ignored duplicate uciok from startup probe");
                else
                    handleEngineLine(line->text);
            }
            delete line;
            serviceAnimationDuringEngineTraffic();
            return 0;
        }
        case WM_APP_ENGINE_EXIT:
            cancelAnimation();
            g_pendingAnimationMove.clear(); g_beforeMove.clear();
            g_dragWaiting = g_dragging = g_dragArmed = false;
            if (GetCapture() == hwnd) ReleaseCapture();
            InvalidateRect(hwnd, nullptr, FALSE);
            KillTimer(hwnd, IDT_ENGINE_STARTUP);
            KillTimer(hwnd, IDT_ENGINE_PROBE);
            g_startupPhase = 0;
            appendConsole(L"Engine stdout closed (process exited or closed its output).");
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
            stopAnimationTimer();
            clearSpriteCache();
            KillTimer(hwnd, IDT_CONSOLE_FLUSH);
            if (g_backDC) {
                SelectObject(g_backDC, g_backOldBitmap);
                DeleteObject(g_backBitmap);
                DeleteDC(g_backDC);
                g_backDC = nullptr;
            }
            if (g_letterFont)
                DeleteObject(g_letterFont);
            if (g_coordFont)
                DeleteObject(g_coordFont);
            if (g_uiFont)
                DeleteObject(g_uiFont);
            if (g_headingFont)
                DeleteObject(g_headingFont);
            if (g_moveFont)
                DeleteObject(g_moveFont);
            if (g_backgroundBrush)
                DeleteObject(g_backgroundBrush);
            if (g_headerBrush)
                DeleteObject(g_headerBrush);
            if (g_surfaceBrush)
                DeleteObject(g_surfaceBrush);
            if (g_inputBrush)
                DeleteObject(g_inputBrush);
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(hwnd, message, wParam, lParam);
    }
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand) {
    g_inst = instance;
    // GDI+ is initialized once for the process and outlives all sprite caches.
    struct GdiPlusLifetime {
        ULONG_PTR token = 0;
        GdiPlusLifetime() {
            Gdiplus::GdiplusStartupInput input;
            g_gdiPlusReady = Gdiplus::GdiplusStartup(&token, &input, nullptr) == Gdiplus::Ok;
        }
        ~GdiPlusLifetime() { if (g_gdiPlusReady) Gdiplus::GdiplusShutdown(token); }
    } gdiplus;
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
        0, wc.lpszClassName, L"Fairy-Stockfish GUI", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        CW_USEDEFAULT, CW_USEDEFAULT, 1000, 760,
        nullptr, nullptr, instance, nullptr);
    if (!g_hwnd)
        return 1;

    HMENU menu = CreateMenu();
    HMENU animationMenu = CreatePopupMenu();
    AppendMenuW(animationMenu, MF_STRING, IDM_ANIM_OFF, L"Off");
    AppendMenuW(animationMenu, MF_STRING, IDM_ANIM_FAST, L"Fast (100 ms)");
    AppendMenuW(animationMenu, MF_STRING | MF_CHECKED, IDM_ANIM_NORMAL, L"Normal (160 ms)");
    AppendMenuW(animationMenu, MF_STRING, IDM_ANIM_SMOOTH, L"Smooth (240 ms)");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(animationMenu), L"Animation Speed");
    SetMenu(g_hwnd, menu);
    ShowWindow(g_hwnd, showCommand);
    UpdateWindow(g_hwnd);
    if (!g_gdiPlusReady) appendConsole(L"GDI+ unavailable; using labeled piece badges.");

    if (!startEngine())
        setStatus(L"Engine launch failed; see Console.");
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    return 0;
}