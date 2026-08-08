#include <windows.h>
#include <tlhelp32.h>
#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <format>
#include <optional>
#include <unordered_map>
#include <string>
#include <vector>

namespace {
struct Handle {
    HANDLE h{};
    explicit Handle(HANDLE value) : h(value) {}
    ~Handle() { if (h && h != INVALID_HANDLE_VALUE) CloseHandle(h); }
    explicit operator bool() const { return h && h != INVALID_HANDLE_VALUE; }
};

template<class... T>
void Log(std::wofstream& out, std::wformat_string<T...> fmt, T&&... values) {
    out << std::format(fmt, std::forward<T>(values)...) << L'\n';
    out.flush();
}

std::optional<DWORD> FindGame() {
    Handle snap(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    PROCESSENTRY32W e{sizeof(e)};
    for (BOOL ok = snap && Process32FirstW(snap.h, &e); ok; ok = Process32NextW(snap.h, &e)) {
        if (!_wcsicmp(e.szExeFile, L"GenshinImpact.exe") || !_wcsicmp(e.szExeFile, L"YuanShen.exe")) return e.th32ProcessID;
    }
    return {};
}

std::optional<DWORD> FindProcessNamed(const wchar_t* name) {
    Handle snap(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    PROCESSENTRY32W e{sizeof(e)};
    for (BOOL ok = snap && Process32FirstW(snap.h, &e); ok; ok = Process32NextW(snap.h, &e))
        if (!_wcsicmp(e.szExeFile, name)) return e.th32ProcessID;
    return {};
}

HANDLE DuplicateGameHandleFromTray(DWORD gamePid, std::wofstream& out) {
    auto trayPid = FindProcessNamed(L"GenshinFpsTray.exe");
    if (!trayPid) { Log(out, L"Utilitaire tray introuvable"); return nullptr; }
    Handle tray(OpenProcess(PROCESS_DUP_HANDLE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, *trayPid));
    if (!tray) { Log(out, L"Ouverture tray PID {} refusée: {}", *trayPid, GetLastError()); return nullptr; }

    struct HandleEntry {
        void* object;
        ULONG_PTR processId;
        ULONG_PTR handleValue;
        ULONG grantedAccess;
        USHORT creatorBackTraceIndex;
        USHORT objectTypeIndex;
        ULONG attributes;
        ULONG reserved;
    };
    struct HandleList { ULONG_PTR count; ULONG_PTR reserved; HandleEntry entries[1]; };
    using QuerySystemFn = LONG (NTAPI*)(ULONG, void*, ULONG, ULONG*);
    const auto query = reinterpret_cast<QuerySystemFn>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQuerySystemInformation"));
    if (!query) return nullptr;
    ULONG size = 1 << 20, needed{};
    std::vector<unsigned char> data;
    LONG status{};
    do {
        data.resize(size);
        status = query(64, data.data(), size, &needed); // SystemExtendedHandleInformation
        if (status == static_cast<LONG>(0xC0000004)) size = needed ? needed + (1 << 20) : size * 2;
    } while (status == static_cast<LONG>(0xC0000004) && size < 256u * 1024 * 1024);
    if (status < 0) { Log(out, L"Énumération des handles refusée: 0x{:08X}", static_cast<ULONG>(status)); return nullptr; }
    const auto* list = reinterpret_cast<const HandleList*>(data.data());
    for (ULONG_PTR i = 0; i < list->count; ++i) {
        const auto& entry = list->entries[i];
        if (entry.processId != *trayPid) continue;
        HANDLE copy{};
        if (!DuplicateHandle(tray.h, reinterpret_cast<HANDLE>(entry.handleValue), GetCurrentProcess(), &copy, 0, FALSE, DUPLICATE_SAME_ACCESS)) continue;
        if (GetProcessId(copy) == gamePid) {
            Log(out, L"Handle du jeu dupliqué depuis tray: valeur=0x{:X}, accès=0x{:X}", entry.handleValue, entry.grantedAccess);
            return copy;
        }
        CloseHandle(copy);
    }
    Log(out, L"Aucun handle du jeu trouvé dans le tray");
    return nullptr;
}

template<class T>
bool Read(HANDLE p, uintptr_t address, T& value) {
    SIZE_T done{};
    return ReadProcessMemory(p, reinterpret_cast<void*>(address), &value, sizeof(value), &done) && done == sizeof(value);
}
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR commandLine, int) {
    wchar_t exePath[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    auto reportPath = std::filesystem::path(exePath).parent_path() / L"diagnostic.txt";
    std::wofstream out(reportPath, std::ios::trunc);
    out.imbue(std::locale(""));
    Log(out, L"Genshin FPS diagnostic - PID outil {}", GetCurrentProcessId());

    auto pid = FindGame();
    if (!pid) { Log(out, L"ERREUR: processus Genshin introuvable"); return 1; }
    Log(out, L"PID jeu: {}", *pid);

    HANDLE inherited = DuplicateGameHandleFromTray(*pid, out);
    Handle process(inherited ? inherited : OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION | SYNCHRONIZE, FALSE, *pid));
    if (!process) { Log(out, L"ERREUR OpenProcess: {}", GetLastError()); return 2; }
    if (inherited) Log(out, L"Handle conservé par le tray: OK");
    else Log(out, L"OpenProcess direct: OK");

    wchar_t imagePath[32768]{};
    DWORD pathSize = 32768;
    if (QueryFullProcessImageNameW(process.h, 0, imagePath, &pathSize)) Log(out, L"Image: {}", imagePath);

    uintptr_t base{};
    DWORD moduleSize{};
    Handle modules(CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, *pid));
    MODULEENTRY32W module{sizeof(module)};
    if (modules && Module32FirstW(modules.h, &module)) {
        base = reinterpret_cast<uintptr_t>(module.modBaseAddr);
        moduleSize = module.modBaseSize;
        Log(out, L"Module via Toolhelp: {} base=0x{:X} taille=0x{:X}", module.szModule, base, moduleSize);
    } else {
        Log(out, L"Toolhelp modules refusé (erreur {}), essai via PEB", GetLastError());
        struct ProcessBasicInfo { void* r1; void* peb; void* r2[2]; ULONG_PTR pid; void* r3; } pbi{};
        using QueryFn = LONG (NTAPI*)(HANDLE, ULONG, void*, ULONG, ULONG*);
        const auto query = reinterpret_cast<QueryFn>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationProcess"));
        ULONG returned{};
        if (!query || query(process.h, 0, &pbi, sizeof(pbi), &returned) < 0 || !pbi.peb ||
            !Read(process.h, reinterpret_cast<uintptr_t>(pbi.peb) + 0x10, base)) {
            Log(out, L"Lecture base via PEB bloquée: {}. Essai VirtualQueryEx.", GetLastError());
            std::unordered_map<uintptr_t, SIZE_T> imageSizes;
            uintptr_t cursor = 0x10000;
            MEMORY_BASIC_INFORMATION mbi{};
            while (cursor < 0x00007FFFFFFF0000ull && VirtualQueryEx(process.h, reinterpret_cast<void*>(cursor), &mbi, sizeof(mbi))) {
                if (mbi.Type == MEM_IMAGE && mbi.AllocationBase)
                    imageSizes[reinterpret_cast<uintptr_t>(mbi.AllocationBase)] += mbi.RegionSize;
                const uintptr_t next = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
                if (next <= cursor) break;
                cursor = next;
            }
            SIZE_T largest{};
            for (const auto& [candidate, size] : imageSizes) {
                if (size > largest) { largest = size; base = candidate; }
            }
            Log(out, L"VirtualQueryEx: {} images; plus grande base=0x{:X} taille-cumulée=0x{:X}", imageSizes.size(), base, largest);
            if (!base) return 3;
        }
        Log(out, L"Base via PEB: 0x{:X}", base);
    }

    unsigned long long requestedRva{};
    int requestedFps{};
    if (swscanf_s(commandLine, L"--write-rva %llx --fps %d", &requestedRva, &requestedFps) == 2 &&
        requestedRva && requestedFps >= 10 && requestedFps <= 480) {
        const uintptr_t target = base + static_cast<uintptr_t>(requestedRva);
        MEMORY_BASIC_INFORMATION mbi{};
        const SIZE_T queried = VirtualQueryEx(process.h, reinterpret_cast<void*>(target), &mbi, sizeof(mbi));
        Log(out, L"TEST WPM: cible=0x{:X} RVA=0x{:X} VirtualQueryEx={} état=0x{:X} protection=0x{:X}",
            target, requestedRva, queried, queried ? mbi.State : 0, queried ? mbi.Protect : 0);
        SIZE_T written{};
        SetLastError(ERROR_SUCCESS);
        const BOOL ok = WriteProcessMemory(process.h, reinterpret_cast<void*>(target), &requestedFps, sizeof(requestedFps), &written);
        Log(out, L"WriteProcessMemory({} FPS): ok={} écrits={} erreur={}", requestedFps, !!ok, written, GetLastError());
        return ok && written == sizeof(requestedFps) ? 0 : 5;
    }

    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 nt{};
    if (!Read(process.h, base, dos) || dos.e_magic != IMAGE_DOS_SIGNATURE ||
        !Read(process.h, base + dos.e_lfanew, nt) || nt.Signature != IMAGE_NT_SIGNATURE) {
        Log(out, L"ERREUR lecture des en-têtes PE: {}", GetLastError()); return 4;
    }
    if (!moduleSize) moduleSize = nt.OptionalHeader.SizeOfImage;
    Log(out, L"Taille image: 0x{:X}", moduleSize);
    Log(out, L"PE: {} sections", nt.FileHeader.NumberOfSections);
    const uintptr_t sectionTable = base + dos.e_lfanew + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + nt.FileHeader.SizeOfOptionalHeader;
    bool foundSection = false;
    for (WORD i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
        IMAGE_SECTION_HEADER section{};
        if (!Read(process.h, sectionTable + i * sizeof(section), section)) continue;
        char sectionName[9]{};
        memcpy(sectionName, section.Name, 8);
        wchar_t wideName[9]{};
        MultiByteToWideChar(CP_ACP, 0, sectionName, -1, wideName, 9);
        Log(out, L"Section {} RVA=0x{:X} taille=0x{:X}", wideName, section.VirtualAddress, section.Misc.VirtualSize);
        if (strcmp(sectionName, "il2cpp") != 0) continue;
        foundSection = true;
        std::vector<unsigned char> bytes(section.Misc.VirtualSize);
        SIZE_T received{};
        SetLastError(ERROR_SUCCESS);
        const BOOL readOk = ReadProcessMemory(process.h, reinterpret_cast<void*>(base + section.VirtualAddress), bytes.data(), bytes.size(), &received);
        Log(out, L"Lecture il2cpp: ok={} lus=0x{:X}/0x{:X} erreur={}", !!readOk, received, bytes.size(), GetLastError());
        bytes.resize(received);

        constexpr std::array<unsigned char, 6> pattern{0xB9, 0x3C, 0, 0, 0, 0xE8};
        size_t matches = 0, jumpMatches = 0, validCandidates = 0;
        for (size_t off = 0; off + pattern.size() <= bytes.size(); ++off) {
            if (memcmp(bytes.data() + off, pattern.data(), pattern.size())) continue;
            ++matches;
            uintptr_t rip = base + section.VirtualAddress + off + 5;
            int32_t rel{};
            uint8_t opcode{};
            if (!Read(process.h, rip + 1, rel) || !Read(process.h, rip + 5 + rel, opcode)) continue;
            const uintptr_t firstDestination = rip + 5 + rel;
            if (opcode != 0xE9) {
                if (matches <= 20) Log(out, L"Match #{} RVA=0x{:X}: destination 0x{:X}, opcode 0x{:02X} (attendu E9)", matches, section.VirtualAddress + off, firstDestination, opcode);
                continue;
            }
            ++jumpMatches;
            for (int hop = 0; hop < 8; ++hop) {
                if (!Read(process.h, rip, opcode) || (opcode != 0xE8 && opcode != 0xE9) || !Read(process.h, rip + 1, rel)) break;
                rip += 5 + rel;
            }
            int32_t displacement{};
            if (!Read(process.h, rip + 2, displacement)) continue;
            uintptr_t candidate = rip + 6 + displacement;
            MEMORY_BASIC_INFORMATION mbi{};
            int current{};
            const bool queried = VirtualQueryEx(process.h, reinterpret_cast<void*>(candidate), &mbi, sizeof(mbi)) != 0;
            const bool valueRead = Read(process.h, candidate, current);
            const DWORD protection = queried ? mbi.Protect : 0;
            const DWORD p = protection & 0xff;
            const bool writable = queried && mbi.State == MEM_COMMIT && !(protection & (PAGE_GUARD | PAGE_NOACCESS)) &&
                (p == PAGE_READWRITE || p == PAGE_WRITECOPY || p == PAGE_EXECUTE_READWRITE || p == PAGE_EXECUTE_WRITECOPY);
            const bool valid = writable && valueRead && current >= 10 && current <= 1000;
            if (valid) ++validCandidates;
            Log(out, L"Candidat RVA=0x{:X}: adresse=0x{:X} protection=0x{:X} lecture={} valeur={} valide={}",
                section.VirtualAddress + off, candidate, protection, valueRead, current, valid);
        }
        Log(out, L"RÉSUMÉ signature: occurrences={} destinations-E9={} candidats-valides={}", matches, jumpMatches, validCandidates);
    }
    if (!foundSection) Log(out, L"ERREUR: section il2cpp absente");
    Log(out, L"Diagnostic terminé (lecture seule).");
    return 0;
}
