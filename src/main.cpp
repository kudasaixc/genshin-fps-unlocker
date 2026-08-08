#include <windows.h>
#include <shellapi.h>
#include <commdlg.h>
#include <tlhelp32.h>
#include <evntrace.h>
#include <evntcons.h>
#include <atomic>
#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <format>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr UINT WM_TRAY = WM_APP + 1;
constexpr UINT_PTR TIMER_APP = 1;
constexpr UINT ID_TRAY = 1;
constexpr UINT IDI_APP_ICON = 101;
constexpr UINT IDM_VSYNC = 100;
constexpr UINT IDM_OVERLAY = 101;
constexpr UINT IDM_EXIT = 102;
constexpr UINT IDM_START_GAME = 103;
constexpr UINT IDM_AUTO_LAUNCH = 104;
constexpr UINT IDM_POWER_SAVE = 105;
constexpr UINT IDM_AUTO_CLOSE = 106;
constexpr UINT IDM_PRIORITY_NORMAL = 110;
constexpr UINT IDM_PRIORITY_ABOVE_NORMAL = 111;
constexpr UINT IDM_PRIORITY_HIGH = 112;
constexpr UINT IDM_SETTINGS = 113;
constexpr UINT IDM_SMART_VRR = 114;
constexpr UINT IDM_DIAGNOSTIC = 115;
constexpr UINT IDM_FPS_BASE = 200;
constexpr UINT ID_SETTINGS_SAVE = 500;
constexpr UINT ID_SETTINGS_BROWSE = 501;
constexpr UINT ID_SETTINGS_DETECT = 502;
constexpr UINT ID_SETTINGS_FPS = 510;
constexpr UINT ID_SETTINGS_PATH = 511;
constexpr UINT ID_SETTINGS_AUTO = 512;
constexpr UINT ID_SETTINGS_POWER = 513;
constexpr UINT ID_SETTINGS_CLOSE = 514;
constexpr UINT ID_SETTINGS_OVERLAY = 515;
constexpr UINT ID_SETTINGS_VRR = 516;
constexpr UINT ID_SETTINGS_FULLSCREEN = 517;
constexpr UINT ID_SETTINGS_EXCLUSIVE = 518;
constexpr UINT ID_SETTINGS_CUSTOM_RES = 519;
constexpr UINT ID_SETTINGS_WIDTH = 520;
constexpr UINT ID_SETTINGS_HEIGHT = 521;
constexpr UINT ID_SETTINGS_MONITOR = 522;
constexpr UINT ID_SETTINGS_HDR = 523;
constexpr UINT ID_SETTINGS_WINDOWS = 524;
constexpr UINT ID_SETTINGS_ARGS = 525;
constexpr UINT ID_SETTINGS_CORNER = 526;
constexpr UINT ID_SETTINGS_OPACITY = 527;
constexpr UINT ID_SETTINGS_STATUS = 528;
constexpr UINT ID_SETTINGS_LANGUAGE = 529;
constexpr std::array<int, 11> kFpsPresets{30, 60, 75, 90, 120, 144, 165, 240, 300, 360, 480};
constexpr wchar_t kMainClass[] = L"GenshinFpsTray.Message";
constexpr wchar_t kOverlayClass[] = L"GenshinFpsTray.Overlay";
constexpr wchar_t kSettingsClass[] = L"GenshinFpsTray.Settings";

bool g_useEnglish = false;

const wchar_t* T(const wchar_t* french, const wchar_t* english) {
    return g_useEnglish ? english : french;
}

struct UniqueHandle {
    HANDLE value{};
    UniqueHandle() = default;
    explicit UniqueHandle(HANDLE h) : value(h) {}
    ~UniqueHandle() { if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value); }
    UniqueHandle(const UniqueHandle&) = delete;
    UniqueHandle& operator=(const UniqueHandle&) = delete;
    UniqueHandle(UniqueHandle&& other) noexcept : value(other.value) { other.value = nullptr; }
    UniqueHandle& operator=(UniqueHandle&& other) noexcept {
        if (this != &other) { if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value); value = other.value; other.value = nullptr; }
        return *this;
    }
    explicit operator bool() const { return value && value != INVALID_HANDLE_VALUE; }
};

std::filesystem::path ConfigPath() {
    wchar_t path[MAX_PATH]{};
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", path, MAX_PATH);
    std::filesystem::path dir = n ? std::filesystem::path(path) / L"GenshinFpsTray" : std::filesystem::current_path();
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir / L"config.ini";
}

struct Settings {
    int fps = 144;
    bool vsync = false;
    bool overlay = true;
    bool autoLaunch = false;
    bool powerSave = true;
    bool autoClose = false;
    bool smartVrr = false;
    int priority = 1; // 0 normal, 1 above normal, 2 high
    std::wstring gamePath;
    bool fullscreen = true;
    bool exclusive = false;
    bool customResolution = false;
    int width = 1920;
    int height = 1080;
    int monitor = 1;
    bool hdr = false;
    bool startWithWindows = false;
    std::wstring additionalArgs;
    int overlayCorner = 1; // 0 TL, 1 TR, 2 BL, 3 BR
    int overlayOpacity = 215;
    bool english = false;

    void Load() {
        const auto p = ConfigPath().wstring();
        fps = std::clamp<int>(GetPrivateProfileIntW(L"general", L"fps", 144, p.c_str()), 10, 480);
        vsync = GetPrivateProfileIntW(L"general", L"vsync", 0, p.c_str()) != 0;
        overlay = GetPrivateProfileIntW(L"general", L"overlay", 1, p.c_str()) != 0;
        autoLaunch = GetPrivateProfileIntW(L"general", L"auto_launch", 0, p.c_str()) != 0;
        powerSave = GetPrivateProfileIntW(L"general", L"power_save", 1, p.c_str()) != 0;
        autoClose = GetPrivateProfileIntW(L"general", L"auto_close", 0, p.c_str()) != 0;
        smartVrr = GetPrivateProfileIntW(L"general", L"smart_vrr", 0, p.c_str()) != 0;
        priority = std::clamp<int>(GetPrivateProfileIntW(L"general", L"priority", 1, p.c_str()), 0, 2);
        wchar_t storedPath[32768]{};
        GetPrivateProfileStringW(L"general", L"game_path", L"", storedPath, 32768, p.c_str());
        gamePath = storedPath;
        fullscreen = GetPrivateProfileIntW(L"launch", L"fullscreen", 1, p.c_str()) != 0;
        exclusive = GetPrivateProfileIntW(L"launch", L"exclusive", 0, p.c_str()) != 0;
        customResolution = GetPrivateProfileIntW(L"launch", L"custom_resolution", 0, p.c_str()) != 0;
        width = std::clamp<int>(GetPrivateProfileIntW(L"launch", L"width", 1920, p.c_str()), 200, 7680);
        height = std::clamp<int>(GetPrivateProfileIntW(L"launch", L"height", 1080, p.c_str()), 200, 4320);
        monitor = std::clamp<int>(GetPrivateProfileIntW(L"launch", L"monitor", 1, p.c_str()), 1, 100);
        hdr = GetPrivateProfileIntW(L"launch", L"hdr", 0, p.c_str()) != 0;
        startWithWindows = GetPrivateProfileIntW(L"general", L"start_with_windows", 0, p.c_str()) != 0;
        wchar_t args[4096]{};
        GetPrivateProfileStringW(L"launch", L"additional_args", L"", args, 4096, p.c_str());
        additionalArgs = args;
        overlayCorner = std::clamp<int>(GetPrivateProfileIntW(L"overlay", L"corner", 1, p.c_str()), 0, 3);
        overlayOpacity = std::clamp<int>(GetPrivateProfileIntW(L"overlay", L"opacity", 215, p.c_str()), 80, 255);
        english = GetPrivateProfileIntW(L"general", L"language", 0, p.c_str()) != 0;
        g_useEnglish = english;
    }
    void Save() const {
        const auto p = ConfigPath().wstring();
        WritePrivateProfileStringW(L"general", L"fps", std::to_wstring(fps).c_str(), p.c_str());
        WritePrivateProfileStringW(L"general", L"vsync", vsync ? L"1" : L"0", p.c_str());
        WritePrivateProfileStringW(L"general", L"overlay", overlay ? L"1" : L"0", p.c_str());
        WritePrivateProfileStringW(L"general", L"auto_launch", autoLaunch ? L"1" : L"0", p.c_str());
        WritePrivateProfileStringW(L"general", L"power_save", powerSave ? L"1" : L"0", p.c_str());
        WritePrivateProfileStringW(L"general", L"auto_close", autoClose ? L"1" : L"0", p.c_str());
        WritePrivateProfileStringW(L"general", L"smart_vrr", smartVrr ? L"1" : L"0", p.c_str());
        WritePrivateProfileStringW(L"general", L"priority", std::to_wstring(priority).c_str(), p.c_str());
        WritePrivateProfileStringW(L"general", L"game_path", gamePath.c_str(), p.c_str());
        WritePrivateProfileStringW(L"general", L"start_with_windows", startWithWindows ? L"1" : L"0", p.c_str());
        WritePrivateProfileStringW(L"launch", L"fullscreen", fullscreen ? L"1" : L"0", p.c_str());
        WritePrivateProfileStringW(L"launch", L"exclusive", exclusive ? L"1" : L"0", p.c_str());
        WritePrivateProfileStringW(L"launch", L"custom_resolution", customResolution ? L"1" : L"0", p.c_str());
        WritePrivateProfileStringW(L"launch", L"width", std::to_wstring(width).c_str(), p.c_str());
        WritePrivateProfileStringW(L"launch", L"height", std::to_wstring(height).c_str(), p.c_str());
        WritePrivateProfileStringW(L"launch", L"monitor", std::to_wstring(monitor).c_str(), p.c_str());
        WritePrivateProfileStringW(L"launch", L"hdr", hdr ? L"1" : L"0", p.c_str());
        WritePrivateProfileStringW(L"launch", L"additional_args", additionalArgs.c_str(), p.c_str());
        WritePrivateProfileStringW(L"overlay", L"corner", std::to_wstring(overlayCorner).c_str(), p.c_str());
        WritePrivateProfileStringW(L"overlay", L"opacity", std::to_wstring(overlayOpacity).c_str(), p.c_str());
        WritePrivateProfileStringW(L"general", L"language", english ? L"1" : L"0", p.c_str());
    }
};

struct ModuleInfo { uintptr_t base{}; DWORD size{}; };

std::optional<DWORD> FindGameProcess() {
    UniqueHandle snap(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    if (!snap) return std::nullopt;
    PROCESSENTRY32W entry{sizeof(entry)};
    for (BOOL ok = Process32FirstW(snap.value, &entry); ok; ok = Process32NextW(snap.value, &entry)) {
        if (_wcsicmp(entry.szExeFile, L"GenshinImpact.exe") == 0 || _wcsicmp(entry.szExeFile, L"YuanShen.exe") == 0)
            return entry.th32ProcessID;
    }
    return std::nullopt;
}

bool IsGameExecutable(const std::filesystem::path& path) {
    if (!std::filesystem::is_regular_file(path)) return false;
    const auto name = path.filename().wstring();
    if (_wcsicmp(name.c_str(), L"GenshinImpact.exe") && _wcsicmp(name.c_str(), L"YuanShen.exe")) return false;
    return std::filesystem::is_directory(path.parent_path() / (path.stem().wstring() + L"_Data"));
}

std::optional<std::filesystem::path> RegistryGamePath() {
    struct Entry { HKEY root; const wchar_t* key; const wchar_t* exe; };
    const Entry entries[]{
        {HKEY_CURRENT_USER, L"SOFTWARE\\Cognosphere\\HYP\\1_1\\hk4e_global", L"GenshinImpact.exe"},
        {HKEY_CURRENT_USER, L"SOFTWARE\\miHoYo\\HYP\\1_1\\hk4e_cn", L"YuanShen.exe"},
    };
    for (const auto& entry : entries) {
        wchar_t install[32768]{};
        DWORD bytes = sizeof(install);
        if (RegGetValueW(entry.root, entry.key, L"GameInstallPath", RRF_RT_REG_SZ, nullptr, install, &bytes) == ERROR_SUCCESS) {
            std::filesystem::path candidate = std::filesystem::path(install) / entry.exe;
            if (IsGameExecutable(candidate)) return candidate;
        }
    }
    return std::nullopt;
}

std::optional<std::filesystem::path> RunningGamePath() {
    const auto pid = FindGameProcess();
    if (!pid) return std::nullopt;
    UniqueHandle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, *pid));
    if (!process) return std::nullopt;
    std::wstring path(32768, L'\0');
    DWORD size = static_cast<DWORD>(path.size());
    if (!QueryFullProcessImageNameW(process.value, 0, path.data(), &size)) return std::nullopt;
    path.resize(size);
    std::filesystem::path candidate(path);
    return IsGameExecutable(candidate) ? std::optional(candidate) : std::nullopt;
}

std::optional<std::filesystem::path> AutoDetectGamePath() {
    if (auto running = RunningGamePath()) return running;
    if (auto registered = RegistryGamePath()) return registered;

    std::vector<std::filesystem::path> roots;
    for (const wchar_t* variable : {L"ProgramFiles", L"ProgramFiles(x86)", L"ProgramW6432"}) {
        wchar_t value[32768]{};
        if (GetEnvironmentVariableW(variable, value, 32768)) roots.emplace_back(value);
    }
    const std::array<std::filesystem::path, 4> suffixes{
        std::filesystem::path(L"Genshin Impact") / L"Genshin Impact game" / L"GenshinImpact.exe",
        std::filesystem::path(L"Genshin Impact game") / L"GenshinImpact.exe",
        std::filesystem::path(L"HoYoPlay") / L"games" / L"Genshin Impact game" / L"GenshinImpact.exe",
        std::filesystem::path(L"Genshin Impact") / L"Genshin Impact Game" / L"YuanShen.exe"
    };
    for (const auto& root : roots) {
        for (const auto& suffix : suffixes) {
            const auto candidate = root / suffix;
            if (IsGameExecutable(candidate)) return candidate;
        }
    }
    return std::nullopt;
}

std::optional<std::filesystem::path> BrowseForGame(HWND owner) {
    wchar_t file[32768]{};
    OPENFILENAMEW dialog{sizeof(dialog)};
    dialog.hwndOwner = owner;
    dialog.lpstrFilter = L"Genshin Impact (GenshinImpact.exe;YuanShen.exe)\0GenshinImpact.exe;YuanShen.exe\0Executables (*.exe)\0*.exe\0\0";
    dialog.lpstrFile = file;
    dialog.nMaxFile = 32768;
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&dialog)) return std::nullopt;
    std::filesystem::path selected(file);
    if (!IsGameExecutable(selected)) {
        MessageBoxW(owner,
                    T(L"Sélectionnez GenshinImpact.exe ou YuanShen.exe dans le dossier du jeu.",
                      L"Select GenshinImpact.exe or YuanShen.exe from the game folder."),
                    T(L"Chemin invalide", L"Invalid path"), MB_OK | MB_ICONERROR);
        return std::nullopt;
    }
    return selected;
}

DWORD PriorityClass(int priority) {
    if (priority == 2) return HIGH_PRIORITY_CLASS;
    if (priority == 1) return ABOVE_NORMAL_PRIORITY_CLASS;
    return NORMAL_PRIORITY_CLASS;
}

std::optional<ModuleInfo> MainModule(DWORD pid, HANDLE process) {
    UniqueHandle snap(CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid));
    if (snap) {
        MODULEENTRY32W entry{sizeof(entry)};
        if (Module32FirstW(snap.value, &entry))
            return ModuleInfo{reinterpret_cast<uintptr_t>(entry.modBaseAddr), entry.modBaseSize};
    }

    // Le jeu peut refuser l'instantané Toolhelp de ses modules. Pour un exécutable x64,
    // l'adresse de l'image principale reste disponible dans le PEB à l'offset 0x10.
    struct ProcessBasicInfo {
        void* reserved1;
        void* pebBaseAddress;
        void* reserved2[2];
        ULONG_PTR uniqueProcessId;
        void* reserved3;
    } pbi{};
    using NtQueryInformationProcessFn = LONG (NTAPI*)(HANDLE, ULONG, void*, ULONG, ULONG*);
    const auto ntdll = GetModuleHandleW(L"ntdll.dll");
    const auto query = reinterpret_cast<NtQueryInformationProcessFn>(GetProcAddress(ntdll, "NtQueryInformationProcess"));
    ULONG returned{};
    if (!query || query(process, 0, &pbi, sizeof(pbi), &returned) < 0 || !pbi.pebBaseAddress) return std::nullopt;
    uintptr_t base{};
    SIZE_T done{};
    if (!ReadProcessMemory(process, static_cast<std::byte*>(pbi.pebBaseAddress) + 0x10, &base, sizeof(base), &done) || done != sizeof(base))
        return std::nullopt;
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 nt{};
    if (!ReadProcessMemory(process, reinterpret_cast<void*>(base), &dos, sizeof(dos), &done) || dos.e_magic != IMAGE_DOS_SIGNATURE ||
        !ReadProcessMemory(process, reinterpret_cast<void*>(base + dos.e_lfanew), &nt, sizeof(nt), &done) || nt.Signature != IMAGE_NT_SIGNATURE)
        return std::nullopt;
    return ModuleInfo{base, nt.OptionalHeader.SizeOfImage};
}

HWND FindGameWindow(DWORD pid) {
    struct Data { DWORD pid; HWND hwnd; } data{pid, nullptr};
    EnumWindows([](HWND hwnd, LPARAM param) -> BOOL {
        auto& d = *reinterpret_cast<Data*>(param);
        DWORD windowPid{};
        GetWindowThreadProcessId(hwnd, &windowPid);
        wchar_t cls[64]{};
        GetClassNameW(hwnd, cls, 64);
        if (windowPid == d.pid && IsWindowVisible(hwnd) && wcscmp(cls, L"UnityWndClass") == 0) {
            d.hwnd = hwnd;
            return FALSE;
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&data));
    return data.hwnd;
}

template <typename T>
bool ReadRemote(HANDLE process, uintptr_t address, T& value) {
    SIZE_T done{};
    return ReadProcessMemory(process, reinterpret_cast<void*>(address), &value, sizeof(T), &done) && done == sizeof(T);
}

bool IsWritable(HANDLE process, uintptr_t address) {
    MEMORY_BASIC_INFORMATION mbi{};
    if (!VirtualQueryEx(process, reinterpret_cast<void*>(address), &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT)
        return false;
    const DWORD p = mbi.Protect & 0xff;
    return p == PAGE_READWRITE || p == PAGE_WRITECOPY || p == PAGE_EXECUTE_READWRITE || p == PAGE_EXECUTE_WRITECOPY;
}

std::optional<uintptr_t> LocateFramerate(HANDLE process, const ModuleInfo& module) {
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 nt{};
    if (!ReadRemote(process, module.base, dos) || dos.e_magic != IMAGE_DOS_SIGNATURE ||
        !ReadRemote(process, module.base + dos.e_lfanew, nt) || nt.Signature != IMAGE_NT_SIGNATURE)
        return std::nullopt;

    const auto sectionTable = module.base + dos.e_lfanew + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + nt.FileHeader.SizeOfOptionalHeader;
    for (WORD i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
        IMAGE_SECTION_HEADER section{};
        if (!ReadRemote(process, sectionTable + i * sizeof(section), section)) continue;
        char name[9]{};
        std::memcpy(name, section.Name, 8);
        if (std::strcmp(name, "il2cpp") != 0) continue;

        const SIZE_T size = section.Misc.VirtualSize;
        if (size < 16 || size > 512ull * 1024 * 1024) return std::nullopt;
        std::vector<std::byte> bytes(size);
        SIZE_T read{};
        if (!ReadProcessMemory(process, reinterpret_cast<void*>(module.base + section.VirtualAddress), bytes.data(), size, &read))
            return std::nullopt;
        bytes.resize(read);
        const std::array<unsigned char, 6> pattern{0xB9, 0x3C, 0x00, 0x00, 0x00, 0xE8};

        for (SIZE_T off = 0; off + pattern.size() <= bytes.size(); ++off) {
            if (std::memcmp(bytes.data() + off, pattern.data(), pattern.size()) != 0) continue;
            uintptr_t rip = module.base + section.VirtualAddress + off + 5;
            int32_t rel{};
            if (!ReadRemote(process, rip + 1, rel)) continue;
            const uintptr_t destination = rip + 5 + rel;
            uint8_t opcode{};
            if (!ReadRemote(process, destination, opcode) || opcode != 0xE9) continue;

            for (int hops = 0; hops < 8; ++hops) {
                if (!ReadRemote(process, rip, opcode)) break;
                if (opcode != 0xE8 && opcode != 0xE9) break;
                if (!ReadRemote(process, rip + 1, rel)) break;
                rip = rip + 5 + rel;
            }
            int32_t displacement{};
            if (!ReadRemote(process, rip + 2, displacement)) continue;
            const uintptr_t candidate = rip + 6 + displacement;
            int current{};
            if (IsWritable(process, candidate) && ReadRemote(process, candidate, current) && current >= 10 && current <= 1000)
                return candidate;
        }
    }
    return std::nullopt;
}

int MonitorRefreshRate(HWND gameWindow) {
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    HMONITOR monitor = MonitorFromWindow(gameWindow, MONITOR_DEFAULTTOPRIMARY);
    if (!GetMonitorInfoW(monitor, &mi)) return 60;
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    if (!EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &mode)) return 60;
    return std::clamp<int>(mode.dmDisplayFrequency, 30, 480);
}

class PresentCounter {
public:
    ~PresentCounter() { Stop(); }
    void Start(DWORD pid) {
        Stop();
        pid_ = pid;
        count_ = 0;
        fps_ = 0;
        onePercentLow_ = 0;
        frameTimeMs_ = 0.0;
        {
            std::lock_guard lock(framesMutex_);
            frameTimestamps_.clear();
        }
        lastSample_ = {};
        sessionName_ = std::format(L"GenshinFpsTray-{}-{}", GetCurrentProcessId(), pid_);
        {
            std::lock_guard lock(initMutex_);
            initialized_ = false;
        }
        running_ = true;
        thread_ = std::thread([this] { Trace(); });
        std::unique_lock lock(initMutex_);
        initCv_.wait(lock, [this] { return initialized_; });
    }
    void Stop() {
        running_ = false;
        const TRACEHANDLE session = session_.load();
        if (session) {
            EVENT_TRACE_PROPERTIES props{};
            props.Wnode.BufferSize = sizeof(props);
            ControlTraceW(session, nullptr, &props, EVENT_TRACE_CONTROL_STOP);
        }
        if (thread_.joinable()) thread_.join();
        session_ = 0;
        fps_ = 0;
    }
    int Sample() {
        const auto now = std::chrono::steady_clock::now();
        if (lastSample_.time_since_epoch().count() == 0) { lastSample_ = now; count_.exchange(0); return fps_; }
        const double seconds = std::chrono::duration<double>(now - lastSample_).count();
        if (seconds >= 0.75) {
            fps_ = static_cast<int>(count_.exchange(0) / seconds + 0.5);
            std::vector<LONGLONG> timestamps;
            {
                std::lock_guard lock(framesMutex_);
                const size_t take = std::min<size_t>(frameTimestamps_.size(), 1200);
                timestamps.assign(frameTimestamps_.end() - take, frameTimestamps_.end());
            }
            LARGE_INTEGER frequency{};
            QueryPerformanceFrequency(&frequency);
            if (timestamps.size() >= 3 && frequency.QuadPart > 0) {
                std::vector<double> intervals;
                intervals.reserve(timestamps.size() - 1);
                double total{};
                for (size_t i = 1; i < timestamps.size(); ++i) {
                    const double ms = 1000.0 * static_cast<double>(timestamps[i] - timestamps[i - 1]) / frequency.QuadPart;
                    if (ms > 0.05 && ms < 1000.0) { intervals.push_back(ms); total += ms; }
                }
                if (!intervals.empty()) {
                    frameTimeMs_ = total / intervals.size();
                    std::sort(intervals.begin(), intervals.end());
                    const size_t p99 = std::min(intervals.size() - 1, static_cast<size_t>(intervals.size() * 0.99));
                    onePercentLow_ = static_cast<int>(1000.0 / intervals[p99] + 0.5);
                }
            }
            lastSample_ = now;
        }
        return fps_;
    }
    bool Available() const { return available_; }
    int OnePercentLow() const { return onePercentLow_; }
    double FrameTimeMs() const { return frameTimeMs_; }

private:
    static void WINAPI EventCallback(EVENT_RECORD* event) {
        auto* self = static_cast<PresentCounter*>(event->UserContext);
        if (!self || event->EventHeader.ProcessId != self->pid_) return;
        static const GUID dxgi = {0xCA11C036, 0x0102, 0x4A2D, {0xA6,0xAD,0xF0,0x3C,0xFE,0xD5,0xD3,0xC9}};
        static const GUID d3d9 = {0x783ACA0A, 0x790E, 0x4D7F, {0x84,0x51,0xAA,0x85,0x05,0x11,0xC6,0xB9}};
        const auto& h = event->EventHeader;
        if ((IsEqualGUID(h.ProviderId, dxgi) && h.EventDescriptor.Id == 0x2a) ||
            (IsEqualGUID(h.ProviderId, d3d9) && h.EventDescriptor.Id == 0x01)) {
            ++self->count_;
            std::lock_guard lock(self->framesMutex_);
            self->frameTimestamps_.push_back(h.TimeStamp.QuadPart);
            if (self->frameTimestamps_.size() > 5000) self->frameTimestamps_.pop_front();
        }
    }

    void Trace() {
        const size_t bytes = sizeof(EVENT_TRACE_PROPERTIES) + (sessionName_.size() + 1) * sizeof(wchar_t);
        std::vector<std::byte> storage(bytes);
        auto* props = reinterpret_cast<EVENT_TRACE_PROPERTIES*>(storage.data());
        props->Wnode.BufferSize = static_cast<ULONG>(bytes);
        props->Wnode.Flags = WNODE_FLAG_TRACED_GUID;
        props->Wnode.ClientContext = 1;
        props->LogFileMode = EVENT_TRACE_REAL_TIME_MODE;
        props->LoggerNameOffset = sizeof(EVENT_TRACE_PROPERTIES);
        TRACEHANDLE session{};
        if (StartTraceW(&session, sessionName_.c_str(), props) != ERROR_SUCCESS) {
            available_ = false;
            running_ = false;
            SignalInitialized();
            return;
        }
        session_ = session;

        static const GUID dxgi = {0xCA11C036, 0x0102, 0x4A2D, {0xA6,0xAD,0xF0,0x3C,0xFE,0xD5,0xD3,0xC9}};
        static const GUID d3d9 = {0x783ACA0A, 0x790E, 0x4D7F, {0x84,0x51,0xAA,0x85,0x05,0x11,0xC6,0xB9}};
        EnableTraceEx2(session, &dxgi, EVENT_CONTROL_CODE_ENABLE_PROVIDER, TRACE_LEVEL_VERBOSE, 0, 0, 0, nullptr);
        EnableTraceEx2(session, &d3d9, EVENT_CONTROL_CODE_ENABLE_PROVIDER, TRACE_LEVEL_VERBOSE, 0, 0, 0, nullptr);

        EVENT_TRACE_LOGFILEW log{};
        log.LoggerName = sessionName_.data();
        log.ProcessTraceMode = PROCESS_TRACE_MODE_REAL_TIME | PROCESS_TRACE_MODE_EVENT_RECORD;
        log.EventRecordCallback = EventCallback;
        log.Context = this;
        TRACEHANDLE trace = OpenTraceW(&log);
        if (trace == INVALID_PROCESSTRACE_HANDLE) {
            available_ = false;
            ControlTraceW(session, nullptr, props, EVENT_TRACE_CONTROL_STOP);
            session_ = 0;
            running_ = false;
            SignalInitialized();
            return;
        }
        available_ = true;
        SignalInitialized();
        ProcessTrace(&trace, 1, nullptr, nullptr);
        CloseTrace(trace);
        available_ = false;
        session_ = 0;
        running_ = false;
    }

    void SignalInitialized() {
        {
            std::lock_guard lock(initMutex_);
            initialized_ = true;
        }
        initCv_.notify_all();
    }

    DWORD pid_{};
    std::atomic<bool> running_{false};
    std::atomic<bool> available_{false};
    std::atomic<uint64_t> count_{0};
    int fps_{};
    int onePercentLow_{};
    double frameTimeMs_{};
    std::mutex framesMutex_;
    std::deque<LONGLONG> frameTimestamps_;
    std::chrono::steady_clock::time_point lastSample_{};
    std::atomic<TRACEHANDLE> session_{0};
    std::wstring sessionName_;
    std::thread thread_;
    std::mutex initMutex_;
    std::condition_variable initCv_;
    bool initialized_{};
};

struct App {
    HINSTANCE instance{};
    HWND mainWindow{};
    HWND overlayWindow{};
    HWND settingsWindow{};
    NOTIFYICONDATAW tray{};
    Settings settings;
    DWORD gamePid{};
    HWND gameWindow{};
    UniqueHandle process;
    uintptr_t fpsAddress{};
    int originalFps{};
    int displayedFps{};
    int locateAttempts{};
    int moduleReadFailures{};
    int attachRetryTicks{};
    DWORD deniedPid{};
    bool accessDeniedNotified{};
    bool memoryBlockedNotified{};
    bool patternFailedNotified{};
    uint64_t writeCount{};
    DWORD lastWriteError{};
    bool uiTest{};
    PresentCounter counter;
};

App g_app;
int TargetFps();

void ApplyStartupRegistration() {
    HKEY key{};
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, nullptr, 0,
                        KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) return;
    if (g_app.settings.startWithWindows) {
        wchar_t exe[MAX_PATH]{};
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        const std::wstring command = L"\"" + std::wstring(exe) + L"\"";
        RegSetValueExW(key, L"GenshinFpsTray", 0, REG_SZ, reinterpret_cast<const BYTE*>(command.c_str()),
                       static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
    } else {
        RegDeleteValueW(key, L"GenshinFpsTray");
    }
    RegCloseKey(key);
}

void Notify(const wchar_t* title, const std::wstring& text, DWORD flags = NIIF_INFO) {
    wcsncpy_s(g_app.tray.szInfoTitle, title, _TRUNCATE);
    wcsncpy_s(g_app.tray.szInfo, text.c_str(), _TRUNCATE);
    g_app.tray.dwInfoFlags = flags;
    g_app.tray.uFlags = NIF_INFO;
    Shell_NotifyIconW(NIM_MODIFY, &g_app.tray);
    g_app.tray.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
}

void ExportDiagnostic() {
    const auto path = ConfigPath().parent_path() / L"diagnostic-report.txt";
    std::wofstream out(path, std::ios::trunc);
    SYSTEMTIME now{};
    GetLocalTime(&now);
    out << L"Genshin FPS Tray diagnostic\n"
        << std::format(L"Date: {:04}-{:02}-{:02} {:02}:{:02}:{:02}\n", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond)
        << L"Version: " APP_VERSION L"\n"
        << L"PID jeu: " << g_app.gamePid << L"\n"
        << std::format(L"Adresse FPS: 0x{:X}\n", g_app.fpsAddress)
        << L"Cible: " << TargetFps() << L"\n"
        << L"FPS mesurés: " << g_app.displayedFps << L"\n"
        << L"1% low: " << g_app.counter.OnePercentLow() << L"\n"
        << L"Frametime moyen: " << g_app.counter.FrameTimeMs() << L" ms\n"
        << L"WriteProcessMemory réussis: " << g_app.writeCount << L"\n"
        << L"Dernière erreur WPM: " << g_app.lastWriteError << L"\n"
        << L"ETW disponible: " << (g_app.counter.Available() ? L"oui" : L"non") << L"\n"
        << L"Chemin du jeu: " << g_app.settings.gamePath << L"\n";
    out.close();
    Notify(T(L"Diagnostic exporté", L"Diagnostics exported"), path.wstring());
}

void RestoreAndDetach() {
    if (g_app.process && g_app.fpsAddress && g_app.originalFps >= 10) {
        SIZE_T written{};
        WriteProcessMemory(g_app.process.value, reinterpret_cast<void*>(g_app.fpsAddress), &g_app.originalFps, sizeof(int), &written);
    }
    g_app.counter.Stop();
    g_app.process = UniqueHandle{};
    g_app.gamePid = 0;
    g_app.gameWindow = nullptr;
    g_app.fpsAddress = 0;
    g_app.originalFps = 0;
    g_app.displayedFps = 0;
    g_app.locateAttempts = 0;
    g_app.moduleReadFailures = 0;
    g_app.writeCount = 0;
    g_app.lastWriteError = ERROR_SUCCESS;
    g_app.patternFailedNotified = false;
    g_app.memoryBlockedNotified = false;
    ShowWindow(g_app.overlayWindow, SW_HIDE);
}

void Attach(DWORD pid) {
    UniqueHandle process(OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION | SYNCHRONIZE, FALSE, pid));
    if (!process) {
        g_app.deniedPid = pid;
        if (!g_app.accessDeniedNotified) {
            Notify(T(L"Accès au processus refusé", L"Process access denied"),
                   T(L"Windows ou la protection du jeu bloque l'accès mémoire, même avec les droits administrateur. Une nouvelle tentative sera faite discrètement.",
                     L"Windows or the game protection is blocking memory access, even with administrator rights. The utility will retry silently."),
                   NIIF_ERROR);
            g_app.accessDeniedNotified = true;
        }
        return;
    }
    g_app.deniedPid = 0;
    g_app.accessDeniedNotified = false;
    g_app.process = std::move(process);
    SetPriorityClass(g_app.process.value, PriorityClass(g_app.settings.priority));
    g_app.gamePid = pid;
    g_app.gameWindow = FindGameWindow(pid);
    g_app.locateAttempts = 0;
    g_app.moduleReadFailures = 0;
    g_app.writeCount = 0;
    g_app.lastWriteError = ERROR_SUCCESS;
}

void LaunchGame() {
    if (g_app.process || FindGameProcess()) {
        Notify(T(L"Genshin est déjà lancé", L"Genshin is already running"),
               T(L"Fermez le jeu avant d'utiliser « Lancer Genshin ».", L"Close the game before using “Launch Genshin”."), NIIF_WARNING);
        return;
    }
    std::filesystem::path path = g_app.settings.gamePath;
    if (!IsGameExecutable(path)) {
        if (auto detected = AutoDetectGamePath()) path = *detected;
        else if (auto selected = BrowseForGame(g_app.mainWindow)) path = *selected;
        else return;
    }
    g_app.settings.gamePath = path.wstring();
    g_app.settings.Save();

    if (g_app.settings.hdr) {
        const wchar_t* hdrKey = _wcsicmp(path.filename().c_str(), L"YuanShen.exe") == 0
            ? L"Software\\miHoYo\\原神" : L"Software\\miHoYo\\Genshin Impact";
        HKEY key{};
        if (RegCreateKeyExW(HKEY_CURRENT_USER, hdrKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) == ERROR_SUCCESS) {
            DWORD enabled = 1;
            RegSetValueExW(key, L"WINDOWS_HDR_ON_h3132281285", 0, REG_DWORD, reinterpret_cast<BYTE*>(&enabled), sizeof(enabled));
            RegCloseKey(key);
        }
    }

    STARTUPINFOW startup{sizeof(startup)};
    PROCESS_INFORMATION info{};
    std::wstring commandLine = L"\"" + path.wstring() + L"\" ";
    if (!g_app.settings.fullscreen) commandLine += L"-popupwindow ";
    if (g_app.settings.customResolution)
        commandLine += std::format(L"-screen-width {} -screen-height {} ", g_app.settings.width, g_app.settings.height);
    commandLine += std::format(L"-screen-fullscreen {} -window-mode {} -monitor {} ",
        g_app.settings.fullscreen ? 1 : 0,
        g_app.settings.exclusive ? L"exclusive" : L"borderless",
        g_app.settings.monitor);
    commandLine += g_app.settings.additionalArgs;
    const std::wstring workingDirectory = path.parent_path().wstring();
    if (!CreateProcessW(path.c_str(), commandLine.data(), nullptr, nullptr, FALSE, 0, nullptr,
                        workingDirectory.c_str(), &startup, &info)) {
        Notify(T(L"Lancement impossible", L"Unable to launch"),
               g_useEnglish ? std::format(L"CreateProcess failed (error {}).", GetLastError())
                            : std::format(L"CreateProcess a échoué (erreur {}).", GetLastError()), NIIF_ERROR);
        return;
    }
    CloseHandle(info.hThread);
    g_app.process = UniqueHandle(info.hProcess);
    g_app.gamePid = info.dwProcessId;
    g_app.gameWindow = nullptr;
    g_app.locateAttempts = 0;
    SetPriorityClass(g_app.process.value, PriorityClass(g_app.settings.priority));
    Notify(T(L"Genshin lancé", L"Genshin launched"),
           T(L"Le handle mémoire a été acquis avant l'initialisation de la protection.",
             L"The memory handle was acquired before the protection initialized."));
}

int TargetFps() {
    if (g_app.settings.powerSave && g_app.gameWindow && GetForegroundWindow() != g_app.gameWindow) return 10;
    if (g_app.settings.smartVrr && g_app.gameWindow) return std::max(30, MonitorRefreshRate(g_app.gameWindow) - 3);
    if (g_app.settings.vsync && g_app.gameWindow) return MonitorRefreshRate(g_app.gameWindow);
    return g_app.settings.fps;
}

void UpdateOverlayPosition() {
    if (!g_app.settings.overlay || !g_app.gameWindow || IsIconic(g_app.gameWindow) || !IsWindowVisible(g_app.gameWindow)) {
        ShowWindow(g_app.overlayWindow, SW_HIDE);
        return;
    }
    RECT client{};
    if (!GetClientRect(g_app.gameWindow, &client)) return;
    POINT topLeft{client.left, client.top}, bottomRight{client.right, client.bottom};
    ClientToScreen(g_app.gameWindow, &topLeft);
    ClientToScreen(g_app.gameWindow, &bottomRight);
    constexpr int width = 184, height = 58, margin = 14;
    int x = (g_app.settings.overlayCorner == 0 || g_app.settings.overlayCorner == 2)
        ? topLeft.x + margin : bottomRight.x - width - margin;
    int y = (g_app.settings.overlayCorner == 0 || g_app.settings.overlayCorner == 1)
        ? topLeft.y + margin : bottomRight.y - height - margin;
    SetWindowPos(g_app.overlayWindow, HWND_TOPMOST, x, y,
                 width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(g_app.overlayWindow, nullptr, FALSE);
}

void Tick() {
    if (g_app.process && WaitForSingleObject(g_app.process.value, 0) == WAIT_OBJECT_0) {
        const bool close = g_app.settings.autoClose;
        RestoreAndDetach();
        if (close) DestroyWindow(g_app.mainWindow);
        return;
    }
    if (!g_app.process) {
        if (auto pid = FindGameProcess()) {
            if (g_app.deniedPid != *pid) {
                g_app.deniedPid = 0;
                g_app.accessDeniedNotified = false;
                g_app.attachRetryTicks = 0;
            }
            if (g_app.attachRetryTicks <= 0) {
                Attach(*pid);
                g_app.attachRetryTicks = 20; // cinq secondes entre les tentatives silencieuses
            } else {
                --g_app.attachRetryTicks;
            }
        } else {
            g_app.deniedPid = 0;
            g_app.accessDeniedNotified = false;
            g_app.attachRetryTicks = 0;
        }
        return;
    }
    if (!g_app.fpsAddress) {
        ++g_app.locateAttempts;
        if (!g_app.gameWindow) g_app.gameWindow = FindGameWindow(g_app.gamePid);
        if (g_app.gameWindow && g_app.locateAttempts % 8 == 1) {
            if (auto module = MainModule(g_app.gamePid, g_app.process.value)) {
                g_app.moduleReadFailures = 0;
                if (auto address = LocateFramerate(g_app.process.value, *module)) {
                    int original{};
                    if (ReadRemote(g_app.process.value, *address, original)) {
                        g_app.fpsAddress = *address;
                        g_app.originalFps = original;
                        g_app.counter.Start(g_app.gamePid);
                        Notify(T(L"Genshin FPS actif", L"Genshin FPS active"),
                               g_useEnglish ? std::format(L"Address validated; current target: {} FPS.", g_app.settings.fps)
                                            : std::format(L"Adresse validée; cible actuelle : {} FPS.", g_app.settings.fps));
                    }
                }
            } else {
                ++g_app.moduleReadFailures;
            }
        }
        if (g_app.moduleReadFailures >= 5 && !g_app.memoryBlockedNotified) {
            Notify(T(L"Lecture mémoire bloquée", L"Memory read blocked"),
                   T(L"Laissez l'utilitaire ouvert puis redémarrez Genshin pour acquérir le handle avant l'activation de sa protection.",
                     L"Leave the utility running, then restart Genshin so it can acquire the handle before protection starts."), NIIF_WARNING);
            g_app.memoryBlockedNotified = true;
        } else if (g_app.locateAttempts >= 120 && g_app.moduleReadFailures == 0 && !g_app.patternFailedNotified) {
            Notify(T(L"Signature introuvable", L"Signature not found"),
                   T(L"La version du jeu n'est pas reconnue; aucune mémoire n'a été modifiée.",
                     L"This game version is not recognized; no memory was modified."), NIIF_WARNING);
            g_app.patternFailedNotified = true;
        }
        return;
    }
    if (!g_app.gameWindow) g_app.gameWindow = FindGameWindow(g_app.gamePid);
    const int target = TargetFps();
    SIZE_T written{};
    if (!WriteProcessMemory(g_app.process.value, reinterpret_cast<void*>(g_app.fpsAddress), &target, sizeof(target), &written) || written != sizeof(target)) {
        g_app.lastWriteError = GetLastError();
        Notify(T(L"Écriture mémoire impossible", L"Memory write failed"),
               T(L"Le limiteur n'a pas pu être mis à jour.", L"The FPS limiter could not be updated."), NIIF_ERROR);
        RestoreAndDetach();
        return;
    }
    ++g_app.writeCount;
    g_app.lastWriteError = ERROR_SUCCESS;
    g_app.displayedFps = g_app.counter.Sample();
    UpdateOverlayPosition();
}

void ShowTrayMenu() {
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, IDM_START_GAME, T(L"Lancer Genshin", L"Launch Genshin"));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (g_app.settings.vsync ? MF_CHECKED : 0), IDM_VSYNC, T(L"VSync (fréquence de l'écran)", L"VSync (display refresh rate)"));
    AppendMenuW(menu, MF_STRING | (g_app.settings.smartVrr ? MF_CHECKED : 0), IDM_SMART_VRR, T(L"VRR intelligent (Hz - 3)", L"Smart VRR (Hz - 3)"));
    AppendMenuW(menu, MF_STRING | (g_app.settings.overlay ? MF_CHECKED : 0), IDM_OVERLAY, T(L"Afficher l'overlay", L"Show overlay"));
    AppendMenuW(menu, MF_STRING | (g_app.settings.powerSave ? MF_CHECKED : 0), IDM_POWER_SAVE, T(L"10 FPS hors focus", L"10 FPS when unfocused"));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    HMENU fps = CreatePopupMenu();
    for (size_t i = 0; i < kFpsPresets.size(); ++i) {
        const UINT state = (!g_app.settings.vsync && g_app.settings.fps == kFpsPresets[i]) ? MF_CHECKED : 0;
        AppendMenuW(fps, MF_STRING | state, IDM_FPS_BASE + static_cast<UINT>(i), std::format(L"{} FPS", kFpsPresets[i]).c_str());
    }
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(fps), T(L"Limiteur FPS", L"FPS limiter"));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (g_app.settings.autoLaunch ? MF_CHECKED : 0), IDM_AUTO_LAUNCH, T(L"Lancer le jeu au démarrage", L"Launch game on startup"));
    AppendMenuW(menu, MF_STRING | (g_app.settings.autoClose ? MF_CHECKED : 0), IDM_AUTO_CLOSE, T(L"Fermer le tray avec le jeu", L"Close tray with game"));
    HMENU priority = CreatePopupMenu();
    AppendMenuW(priority, MF_STRING | (g_app.settings.priority == 0 ? MF_CHECKED : 0), IDM_PRIORITY_NORMAL, T(L"Normale", L"Normal"));
    AppendMenuW(priority, MF_STRING | (g_app.settings.priority == 1 ? MF_CHECKED : 0), IDM_PRIORITY_ABOVE_NORMAL, T(L"Supérieure à la normale", L"Above normal"));
    AppendMenuW(priority, MF_STRING | (g_app.settings.priority == 2 ? MF_CHECKED : 0), IDM_PRIORITY_HIGH, T(L"Haute", L"High"));
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(priority), T(L"Priorité du jeu", L"Game priority"));
    AppendMenuW(menu, MF_STRING, IDM_SETTINGS, T(L"Réglages…", L"Settings…"));
    AppendMenuW(menu, MF_STRING, IDM_DIAGNOSTIC, T(L"Exporter un diagnostic", L"Export diagnostics"));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_EXIT, T(L"Quitter", L"Exit"));
    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(g_app.mainWindow);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, 0, g_app.mainWindow, nullptr);
    DestroyMenu(menu);
}

LRESULT CALLBACK OverlayProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc{};
        GetClientRect(hwnd, &rc);
        HBRUSH bg = CreateSolidBrush(RGB(18, 18, 22));
        FillRect(dc, &rc, bg);
        DeleteObject(bg);
        SetBkMode(dc, TRANSPARENT);
        const int target = TargetFps();
        const bool healthy = g_app.displayedFps <= 0 || g_app.displayedFps >= static_cast<int>(target * 0.88);
        SetTextColor(dc, healthy ? RGB(120, 240, 180) : RGB(255, 190, 92));
        HFONT font = CreateFontW(-21, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                 OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        HGDIOBJ old = SelectObject(dc, font);
        const std::wstring text = (g_app.counter.Available() && g_app.displayedFps > 0)
            ? std::format(L"{} FPS   ·   {} 1%", g_app.displayedFps, g_app.counter.OnePercentLow())
            : std::format(L"CAP {}", TargetFps());
        RECT first = rc;
        first.bottom = 35;
        DrawTextW(dc, text.c_str(), -1, &first, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SelectObject(dc, old);
        DeleteObject(font);
        SetTextColor(dc, RGB(180, 188, 204));
        HFONT small = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                  OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        old = SelectObject(dc, small);
        RECT second = rc;
        second.top = 32;
        const std::wstring detail = std::format(L"{:.1f} ms   ·   limite {}", g_app.counter.FrameTimeMs(), target);
        DrawTextW(dc, detail.c_str(), -1, &second, DT_CENTER | DT_TOP | DT_SINGLELINE);
        SelectObject(dc, old);
        DeleteObject(small);
        EndPaint(hwnd, &ps);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

HWND AddSettingControl(HWND parent, const wchar_t* cls, const wchar_t* text, DWORD style,
                       int x, int y, int w, int h, UINT id = 0) {
    HWND control = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h,
                                   parent, reinterpret_cast<HMENU>(static_cast<UINT_PTR>(id)), g_app.instance, nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), TRUE);
    return control;
}

int GetControlInt(HWND hwnd, UINT id, int fallback, int low, int high) {
    wchar_t text[64]{};
    GetWindowTextW(GetDlgItem(hwnd, id), text, 64);
    wchar_t* end{};
    long value = wcstol(text, &end, 10);
    if (end == text) value = fallback;
    return std::clamp<int>(static_cast<int>(value), low, high);
}

void SetControlInt(HWND hwnd, UINT id, int value) {
    SetWindowTextW(GetDlgItem(hwnd, id), std::to_wstring(value).c_str());
}

void PopulateSettingsWindow(HWND hwnd) {
    SetControlInt(hwnd, ID_SETTINGS_FPS, g_app.settings.fps);
    SetWindowTextW(GetDlgItem(hwnd, ID_SETTINGS_PATH), g_app.settings.gamePath.c_str());
    CheckDlgButton(hwnd, ID_SETTINGS_AUTO, g_app.settings.autoLaunch ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd, ID_SETTINGS_POWER, g_app.settings.powerSave ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd, ID_SETTINGS_CLOSE, g_app.settings.autoClose ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd, ID_SETTINGS_OVERLAY, g_app.settings.overlay ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd, ID_SETTINGS_VRR, g_app.settings.smartVrr ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd, ID_SETTINGS_FULLSCREEN, g_app.settings.fullscreen ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd, ID_SETTINGS_EXCLUSIVE, g_app.settings.exclusive ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd, ID_SETTINGS_CUSTOM_RES, g_app.settings.customResolution ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd, ID_SETTINGS_HDR, g_app.settings.hdr ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd, ID_SETTINGS_WINDOWS, g_app.settings.startWithWindows ? BST_CHECKED : BST_UNCHECKED);
    SetControlInt(hwnd, ID_SETTINGS_WIDTH, g_app.settings.width);
    SetControlInt(hwnd, ID_SETTINGS_HEIGHT, g_app.settings.height);
    SetControlInt(hwnd, ID_SETTINGS_MONITOR, g_app.settings.monitor);
    SetControlInt(hwnd, ID_SETTINGS_OPACITY, g_app.settings.overlayOpacity);
    SetWindowTextW(GetDlgItem(hwnd, ID_SETTINGS_ARGS), g_app.settings.additionalArgs.c_str());
    SendMessageW(GetDlgItem(hwnd, ID_SETTINGS_CORNER), CB_SETCURSEL, g_app.settings.overlayCorner, 0);
    SendMessageW(GetDlgItem(hwnd, ID_SETTINGS_LANGUAGE), CB_SETCURSEL, g_app.settings.english ? 1 : 0, 0);
}

void SaveSettingsWindow(HWND hwnd) {
    g_app.settings.fps = GetControlInt(hwnd, ID_SETTINGS_FPS, 144, 10, 480);
    wchar_t path[32768]{};
    GetWindowTextW(GetDlgItem(hwnd, ID_SETTINGS_PATH), path, 32768);
    g_app.settings.gamePath = path;
    g_app.settings.autoLaunch = IsDlgButtonChecked(hwnd, ID_SETTINGS_AUTO) == BST_CHECKED;
    g_app.settings.powerSave = IsDlgButtonChecked(hwnd, ID_SETTINGS_POWER) == BST_CHECKED;
    g_app.settings.autoClose = IsDlgButtonChecked(hwnd, ID_SETTINGS_CLOSE) == BST_CHECKED;
    g_app.settings.overlay = IsDlgButtonChecked(hwnd, ID_SETTINGS_OVERLAY) == BST_CHECKED;
    g_app.settings.smartVrr = IsDlgButtonChecked(hwnd, ID_SETTINGS_VRR) == BST_CHECKED;
    if (g_app.settings.smartVrr) g_app.settings.vsync = false;
    g_app.settings.fullscreen = IsDlgButtonChecked(hwnd, ID_SETTINGS_FULLSCREEN) == BST_CHECKED;
    g_app.settings.exclusive = IsDlgButtonChecked(hwnd, ID_SETTINGS_EXCLUSIVE) == BST_CHECKED;
    g_app.settings.customResolution = IsDlgButtonChecked(hwnd, ID_SETTINGS_CUSTOM_RES) == BST_CHECKED;
    g_app.settings.hdr = IsDlgButtonChecked(hwnd, ID_SETTINGS_HDR) == BST_CHECKED;
    g_app.settings.startWithWindows = IsDlgButtonChecked(hwnd, ID_SETTINGS_WINDOWS) == BST_CHECKED;
    g_app.settings.width = GetControlInt(hwnd, ID_SETTINGS_WIDTH, 1920, 200, 7680);
    g_app.settings.height = GetControlInt(hwnd, ID_SETTINGS_HEIGHT, 1080, 200, 4320);
    g_app.settings.monitor = GetControlInt(hwnd, ID_SETTINGS_MONITOR, 1, 1, 100);
    g_app.settings.overlayOpacity = GetControlInt(hwnd, ID_SETTINGS_OPACITY, 215, 80, 255);
    wchar_t args[4096]{};
    GetWindowTextW(GetDlgItem(hwnd, ID_SETTINGS_ARGS), args, 4096);
    g_app.settings.additionalArgs = args;
    const LRESULT corner = SendMessageW(GetDlgItem(hwnd, ID_SETTINGS_CORNER), CB_GETCURSEL, 0, 0);
    if (corner >= 0 && corner <= 3) g_app.settings.overlayCorner = static_cast<int>(corner);
    const LRESULT language = SendMessageW(GetDlgItem(hwnd, ID_SETTINGS_LANGUAGE), CB_GETCURSEL, 0, 0);
    g_app.settings.english = language == 1;
    g_useEnglish = g_app.settings.english;
    g_app.settings.Save();
    ApplyStartupRegistration();
    SetLayeredWindowAttributes(g_app.overlayWindow, RGB(18, 18, 22), static_cast<BYTE>(g_app.settings.overlayOpacity), LWA_ALPHA);
    Notify(T(L"Réglages enregistrés", L"Settings saved"),
           g_useEnglish
               ? std::format(L"Active profile: {} FPS{}.", TargetFps(), g_app.settings.smartVrr ? L" (VRR)" : L"")
               : std::format(L"Profil actif : {} FPS{}.", TargetFps(), g_app.settings.smartVrr ? L" (VRR)" : L""));
}

LRESULT CALLBACK SettingsProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        AddSettingControl(hwnd, L"STATIC", T(L"PROFIL DE FLUIDITÉ", L"PERFORMANCE PROFILE"), SS_LEFT, 18, 15, 260, 22);
        AddSettingControl(hwnd, L"STATIC", T(L"Langue", L"Language"), SS_LEFT, 310, 17, 64, 20);
        HWND language = AddSettingControl(hwnd, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, 378, 12, 117, 100, ID_SETTINGS_LANGUAGE);
        SendMessageW(language, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Français"));
        SendMessageW(language, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"English"));
        AddSettingControl(hwnd, L"STATIC", T(L"Limite FPS", L"FPS limit"), SS_LEFT, 18, 48, 90, 20);
        AddSettingControl(hwnd, L"EDIT", L"144", WS_BORDER | ES_NUMBER, 115, 44, 70, 24, ID_SETTINGS_FPS);
        AddSettingControl(hwnd, L"BUTTON", T(L"VRR intelligent (fréquence de l'écran − 3)", L"Smart VRR (display refresh rate − 3)"), BS_AUTOCHECKBOX, 205, 45, 290, 22, ID_SETTINGS_VRR);
        AddSettingControl(hwnd, L"STATIC", T(L"Chemin du jeu", L"Game path"), SS_LEFT, 18, 82, 90, 20);
        AddSettingControl(hwnd, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, 115, 78, 270, 24, ID_SETTINGS_PATH);
        AddSettingControl(hwnd, L"BUTTON", T(L"Auto", L"Detect"), BS_PUSHBUTTON, 391, 78, 57, 24, ID_SETTINGS_DETECT);
        AddSettingControl(hwnd, L"BUTTON", L"…", BS_PUSHBUTTON, 454, 78, 41, 24, ID_SETTINGS_BROWSE);

        AddSettingControl(hwnd, L"BUTTON", T(L"COMPORTEMENT", L"BEHAVIOR"), BS_GROUPBOX, 12, 115, 490, 104);
        AddSettingControl(hwnd, L"BUTTON", T(L"Lancer le jeu au démarrage", L"Launch game on startup"), BS_AUTOCHECKBOX, 28, 139, 215, 22, ID_SETTINGS_AUTO);
        AddSettingControl(hwnd, L"BUTTON", T(L"10 FPS hors focus", L"10 FPS when unfocused"), BS_AUTOCHECKBOX, 260, 139, 210, 22, ID_SETTINGS_POWER);
        AddSettingControl(hwnd, L"BUTTON", T(L"Fermer avec le jeu", L"Close with game"), BS_AUTOCHECKBOX, 28, 170, 190, 22, ID_SETTINGS_CLOSE);
        AddSettingControl(hwnd, L"BUTTON", T(L"Démarrer avec Windows", L"Start with Windows"), BS_AUTOCHECKBOX, 260, 170, 210, 22, ID_SETTINGS_WINDOWS);

        AddSettingControl(hwnd, L"BUTTON", T(L"LANCEMENT ET AFFICHAGE", L"LAUNCH AND DISPLAY"), BS_GROUPBOX, 12, 226, 490, 150);
        AddSettingControl(hwnd, L"BUTTON", T(L"Plein écran", L"Fullscreen"), BS_AUTOCHECKBOX, 28, 250, 130, 22, ID_SETTINGS_FULLSCREEN);
        AddSettingControl(hwnd, L"BUTTON", T(L"Exclusif", L"Exclusive"), BS_AUTOCHECKBOX, 170, 250, 110, 22, ID_SETTINGS_EXCLUSIVE);
        AddSettingControl(hwnd, L"BUTTON", L"HDR Windows", BS_AUTOCHECKBOX, 300, 250, 140, 22, ID_SETTINGS_HDR);
        AddSettingControl(hwnd, L"BUTTON", T(L"Résolution personnalisée", L"Custom resolution"), BS_AUTOCHECKBOX, 28, 282, 190, 22, ID_SETTINGS_CUSTOM_RES);
        AddSettingControl(hwnd, L"EDIT", L"1920", WS_BORDER | ES_NUMBER, 225, 280, 70, 24, ID_SETTINGS_WIDTH);
        AddSettingControl(hwnd, L"STATIC", L"×", SS_CENTER, 299, 283, 18, 20);
        AddSettingControl(hwnd, L"EDIT", L"1080", WS_BORDER | ES_NUMBER, 321, 280, 70, 24, ID_SETTINGS_HEIGHT);
        AddSettingControl(hwnd, L"STATIC", T(L"Écran", L"Display"), SS_LEFT, 398, 283, 52, 20);
        AddSettingControl(hwnd, L"EDIT", L"1", WS_BORDER | ES_NUMBER, 452, 280, 35, 24, ID_SETTINGS_MONITOR);
        AddSettingControl(hwnd, L"STATIC", T(L"Arguments supplémentaires", L"Additional arguments"), SS_LEFT, 28, 321, 165, 20);
        AddSettingControl(hwnd, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, 195, 317, 292, 24, ID_SETTINGS_ARGS);

        AddSettingControl(hwnd, L"BUTTON", T(L"OVERLAY ET MESURES", L"OVERLAY AND METRICS"), BS_GROUPBOX, 12, 383, 490, 85);
        AddSettingControl(hwnd, L"BUTTON", T(L"Afficher FPS, 1% low et frametime", L"Show FPS, 1% low and frame time"), BS_AUTOCHECKBOX, 28, 407, 270, 22, ID_SETTINGS_OVERLAY);
        AddSettingControl(hwnd, L"STATIC", T(L"Coin", L"Corner"), SS_LEFT, 303, 408, 44, 20);
        HWND combo = AddSettingControl(hwnd, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, 340, 404, 147, 140, ID_SETTINGS_CORNER);
        const std::array<const wchar_t*, 4> corners = g_useEnglish
            ? std::array<const wchar_t*, 4>{L"Top left", L"Top right", L"Bottom left", L"Bottom right"}
            : std::array<const wchar_t*, 4>{L"Haut gauche", L"Haut droite", L"Bas gauche", L"Bas droite"};
        for (const wchar_t* corner : corners) SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(corner));
        AddSettingControl(hwnd, L"STATIC", T(L"Opacité (80–255)", L"Opacity (80–255)"), SS_LEFT, 28, 439, 120, 20);
        AddSettingControl(hwnd, L"EDIT", L"215", WS_BORDER | ES_NUMBER, 155, 435, 65, 24, ID_SETTINGS_OPACITY);

        AddSettingControl(hwnd, L"BUTTON", T(L"Enregistrer", L"Save"), BS_DEFPUSHBUTTON, 300, 482, 95, 30, ID_SETTINGS_SAVE);
        AddSettingControl(hwnd, L"BUTTON", T(L"Fermer", L"Close"), BS_PUSHBUTTON, 407, 482, 95, 30, IDCANCEL);
        AddSettingControl(hwnd, L"STATIC", T(L"En attente du jeu", L"Waiting for game"), SS_LEFT, 18, 522, 470, 22, ID_SETTINGS_STATUS);
        PopulateSettingsWindow(hwnd);
        SetTimer(hwnd, 1, 500, nullptr);
        return 0;
    }
    case WM_TIMER: {
        std::wstring status;
        if (!g_app.process) status = T(L"● En attente du jeu", L"● Waiting for game");
        else if (!g_app.fpsAddress) status = T(L"● Handle acquis · analyse…", L"● Handle acquired · scanning…");
        else status = g_useEnglish
            ? std::format(L"● Active · {} writes", g_app.writeCount)
            : std::format(L"● Actif · {} écritures", g_app.writeCount);
        SetWindowTextW(GetDlgItem(hwnd, ID_SETTINGS_STATUS), status.c_str());
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wParam) == ID_SETTINGS_LANGUAGE && HIWORD(wParam) == CBN_SELCHANGE) {
            const LRESULT language = SendMessageW(GetDlgItem(hwnd, ID_SETTINGS_LANGUAGE), CB_GETCURSEL, 0, 0);
            g_app.settings.english = language == 1;
            g_useEnglish = g_app.settings.english;
            g_app.settings.Save();
            DestroyWindow(hwnd);
            PostMessageW(g_app.mainWindow, WM_COMMAND, IDM_SETTINGS, 0);
            return 0;
        }
        if (LOWORD(wParam) == ID_SETTINGS_DETECT) {
            if (auto detected = AutoDetectGamePath()) {
                SetWindowTextW(GetDlgItem(hwnd, ID_SETTINGS_PATH), detected->c_str());
                SetWindowTextW(GetDlgItem(hwnd, ID_SETTINGS_STATUS), T(L"● Jeu détecté automatiquement", L"● Game detected automatically"));
            } else {
                MessageBoxW(hwnd,
                            T(L"Installation introuvable. Utilisez le bouton … pour sélectionner le jeu.",
                              L"Installation not found. Use the … button to select the game."),
                            T(L"Détection automatique", L"Automatic detection"), MB_OK | MB_ICONINFORMATION);
            }
            return 0;
        }
        if (LOWORD(wParam) == ID_SETTINGS_BROWSE) {
            if (auto selected = BrowseForGame(hwnd)) SetWindowTextW(GetDlgItem(hwnd, ID_SETTINGS_PATH), selected->c_str());
            return 0;
        }
        if (LOWORD(wParam) == ID_SETTINGS_SAVE) { SaveSettingsWindow(hwnd); return 0; }
        if (LOWORD(wParam) == IDCANCEL) { DestroyWindow(hwnd); return 0; }
        break;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, 1);
        g_app.settingsWindow = nullptr;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void ShowSettingsWindow() {
    if (g_app.settingsWindow) {
        ShowWindow(g_app.settingsWindow, SW_RESTORE);
        SetForegroundWindow(g_app.settingsWindow);
        return;
    }
    g_app.settingsWindow = CreateWindowExW(WS_EX_CONTROLPARENT, kSettingsClass,
        T(L"Genshin FPS Tray — Réglages", L"Genshin FPS Tray — Settings"),
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, CW_USEDEFAULT, CW_USEDEFAULT, 530, 590,
        nullptr, nullptr, g_app.instance, nullptr);
    ShowWindow(g_app.settingsWindow, SW_SHOW);
    UpdateWindow(g_app.settingsWindow);
}

LRESULT CALLBACK MainProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        if (!g_app.uiTest) SetTimer(hwnd, TIMER_APP, 250, nullptr);
        return 0;
    case WM_TIMER:
        Tick();
        return 0;
    case WM_TRAY:
        if (LOWORD(lParam) == WM_RBUTTONUP || LOWORD(lParam) == WM_CONTEXTMENU) ShowTrayMenu();
        else if (LOWORD(lParam) == WM_LBUTTONDBLCLK) ShowSettingsWindow();
        return 0;
    case WM_HOTKEY:
        if (wParam == 1) {
            auto it = std::find(kFpsPresets.begin(), kFpsPresets.end(), g_app.settings.fps);
            g_app.settings.fps = (it == kFpsPresets.end() || ++it == kFpsPresets.end()) ? kFpsPresets.front() : *it;
            g_app.settings.vsync = false;
            g_app.settings.smartVrr = false;
            g_app.settings.Save();
            Notify(T(L"Profil FPS", L"FPS profile"), g_useEnglish
                ? std::format(L"New limit: {} FPS.", g_app.settings.fps)
                : std::format(L"Nouvelle limite : {} FPS.", g_app.settings.fps));
        } else if (wParam == 2) {
            g_app.settings.overlay = !g_app.settings.overlay;
            g_app.settings.Save();
        }
        return 0;
    case WM_COMMAND: {
        const UINT id = LOWORD(wParam);
        if (id == IDM_EXIT) { DestroyWindow(hwnd); return 0; }
        if (id == IDM_START_GAME) { LaunchGame(); return 0; }
        if (id == IDM_DIAGNOSTIC) { ExportDiagnostic(); return 0; }
        if (id == IDM_SETTINGS) { ShowSettingsWindow(); return 0; }
        if (id == IDM_VSYNC) { g_app.settings.vsync = !g_app.settings.vsync; if (g_app.settings.vsync) g_app.settings.smartVrr = false; }
        else if (id == IDM_SMART_VRR) { g_app.settings.smartVrr = !g_app.settings.smartVrr; if (g_app.settings.smartVrr) g_app.settings.vsync = false; }
        else if (id == IDM_OVERLAY) g_app.settings.overlay = !g_app.settings.overlay;
        else if (id == IDM_POWER_SAVE) g_app.settings.powerSave = !g_app.settings.powerSave;
        else if (id == IDM_AUTO_LAUNCH) g_app.settings.autoLaunch = !g_app.settings.autoLaunch;
        else if (id == IDM_AUTO_CLOSE) g_app.settings.autoClose = !g_app.settings.autoClose;
        else if (id == IDM_PRIORITY_NORMAL || id == IDM_PRIORITY_ABOVE_NORMAL || id == IDM_PRIORITY_HIGH) {
            g_app.settings.priority = static_cast<int>(id - IDM_PRIORITY_NORMAL);
            if (g_app.process) SetPriorityClass(g_app.process.value, PriorityClass(g_app.settings.priority));
        }
        else if (id >= IDM_FPS_BASE && id < IDM_FPS_BASE + kFpsPresets.size()) {
            g_app.settings.fps = kFpsPresets[id - IDM_FPS_BASE];
            g_app.settings.vsync = false;
            g_app.settings.smartVrr = false;
        }
        g_app.settings.Save();
        return 0;
    }
    case WM_DESTROY:
        KillTimer(hwnd, TIMER_APP);
        UnregisterHotKey(hwnd, 1);
        UnregisterHotKey(hwnd, 2);
        RestoreAndDetach();
        Shell_NotifyIconW(NIM_DELETE, &g_app.tray);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR commandLine, int) {
    g_app.uiTest = commandLine && wcsstr(commandLine, L"--ui-test");
    const wchar_t* mutexName = g_app.uiTest ? L"Local\\GenshinFpsTray.UiTest" : L"Local\\GenshinFpsTray.Singleton";
    HANDLE mutex = CreateMutexW(nullptr, TRUE, mutexName);
    if (!mutex || GetLastError() == ERROR_ALREADY_EXISTS) { if (mutex) CloseHandle(mutex); return 0; }

    g_app.instance = instance;
    g_app.settings.Load();
    WNDCLASSEXW mainClass{sizeof(mainClass)};
    mainClass.hInstance = instance;
    mainClass.lpfnWndProc = MainProc;
    mainClass.lpszClassName = kMainClass;
    mainClass.hIcon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE));
    RegisterClassExW(&mainClass);
    WNDCLASSEXW overlayClass{sizeof(overlayClass)};
    overlayClass.hInstance = instance;
    overlayClass.lpfnWndProc = OverlayProc;
    overlayClass.lpszClassName = kOverlayClass;
    overlayClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&overlayClass);
    WNDCLASSEXW settingsClass{sizeof(settingsClass)};
    settingsClass.hInstance = instance;
    settingsClass.lpfnWndProc = SettingsProc;
    settingsClass.lpszClassName = kSettingsClass;
    settingsClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    settingsClass.hIcon = mainClass.hIcon;
    settingsClass.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    RegisterClassExW(&settingsClass);

    g_app.mainWindow = CreateWindowExW(0, kMainClass, L"Genshin FPS Tray", WS_OVERLAPPED, 0, 0, 0, 0, nullptr, nullptr, instance, nullptr);
    g_app.overlayWindow = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        kOverlayClass, L"", WS_POPUP, 0, 0, 116, 40, nullptr, nullptr, instance, nullptr);
    SetLayeredWindowAttributes(g_app.overlayWindow, RGB(18, 18, 22), static_cast<BYTE>(g_app.settings.overlayOpacity), LWA_ALPHA);

    g_app.tray.cbSize = sizeof(g_app.tray);
    g_app.tray.hWnd = g_app.mainWindow;
    g_app.tray.uID = ID_TRAY;
    g_app.tray.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    g_app.tray.uCallbackMessage = WM_TRAY;
    g_app.tray.hIcon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, 16, 16, 0));
    wcscpy_s(g_app.tray.szTip, L"Genshin FPS Tray");
    Shell_NotifyIconW(NIM_ADD, &g_app.tray);
    g_app.tray.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &g_app.tray);
    RegisterHotKey(g_app.mainWindow, 1, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, VK_F11);
    RegisterHotKey(g_app.mainWindow, 2, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, VK_F12);
    if (g_app.uiTest) ShowSettingsWindow();
    else if (g_app.settings.autoLaunch) PostMessageW(g_app.mainWindow, WM_COMMAND, IDM_START_GAME, 0);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    ReleaseMutex(mutex);
    CloseHandle(mutex);
    return static_cast<int>(msg.wParam);
}
