// "Play DW4 Complete Edition.exe": starts the game, as "Play DW4 Complete Edition.cmd" beside it does, for Steam, shortcuts and other launchers that want a program.
// It stays until the game is closed, so whoever started it sees the game as running, and it ends the game when it is ended itself. What stands behind its name is handed on (--fullscreen).
// The two files have to say the same: a change here goes into the .cmd as well. Built by native/make_release.py; by itself: play_build.sh.
#include <windows.h>
#include <shlobj.h>
#include <string>

namespace {
using Text = std::wstring;

bool there(const Text &path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

Text variable(const wchar_t *name) {
    const DWORD size = GetEnvironmentVariableW(name, nullptr, 0);
    if (!size) return {};
    Text value(size, 0);
    value.resize(GetEnvironmentVariableW(name, value.data(), size));
    return value;
}

// the folder this program lies in, with a backslash at its end
Text own_folder() {
    Text path(32768, 0);
    path.resize(GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size())));
    return path.substr(0, path.find_last_of(L'\\') + 1);
}

// what stands behind the program's name on the command line, untouched
Text words_behind() {
    const wchar_t *at = GetCommandLineW();
    bool quoted = false;
    for (; *at && (quoted || (*at != L' ' && *at != L'\t')); ++at)
        if (*at == L'"') quoted = !quoted;
    while (*at == L' ' || *at == L'\t') ++at;
    return at;
}

// native\discs.txt, written by the setup: lines NAME=path in UTF-8
void read_discs(const Text &file, Text &xl, Text &empires) {
    HANDLE in = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (in == INVALID_HANDLE_VALUE) return;
    std::string bytes(65536, 0);
    DWORD got = 0;
    if (!ReadFile(in, bytes.data(), static_cast<DWORD>(bytes.size()), &got, nullptr)) got = 0;
    CloseHandle(in);
    Text text(got, 0);
    text.resize(got ? MultiByteToWideChar(CP_UTF8, 0, bytes.data(), static_cast<int>(got), text.data(), static_cast<int>(got)) : 0);
    if (!text.empty() && text[0] == 0xFEFF) text.erase(0, 1);
    for (size_t from = 0; from < text.size();) {
        size_t to = text.find_first_of(L"\r\n", from);
        if (to == Text::npos) to = text.size();
        const Text line = text.substr(from, to - from);
        if (line.rfind(L"XL=", 0) == 0 && line.size() > 3) xl = line.substr(3);
        if (line.rfind(L"EMPIRES=", 0) == 0 && line.size() > 8) empires = line.substr(8);
        from = to + 1;
    }
}

// what the player picked in RecompLauncher; a .chd has become an .iso in the setup, and discs.txt says where
void picked(const wchar_t *name, Text &disc) {
    const Text value = variable(name);
    if (value.size() > 4 && !lstrcmpiW(value.c_str() + value.size() - 4, L".iso")) disc = value;
}

int say(const Text &text) {
    if (variable(L"RECOMPLAUNCHER").empty()) MessageBoxW(nullptr, text.c_str(), L"Dynasty Warriors 4 Complete Edition", MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND);
    return 1;
}

// Starts a program and waits for its end; answers what it ended with. With "together" it does not outlive this one.
int run(const Text &program, Text command, const Text &folder, DWORD how, bool together) {
    STARTUPINFOW start{};
    start.cb = sizeof start;
    start.dwFlags = STARTF_USESTDHANDLES;
    start.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    start.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    start.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    if (!start.hStdOutput && !start.hStdError) start.dwFlags = 0;
    PROCESS_INFORMATION made{};
    if (!CreateProcessW(program.c_str(), command.data(), nullptr, nullptr, start.dwFlags != 0, how | CREATE_SUSPENDED, nullptr, folder.c_str(), &start, &made))
        return say(L"This program could not be started (Windows says " + std::to_wstring(GetLastError()) + L"):\n\n" + program);
    if (together) {
        HANDLE group = CreateJobObjectW(nullptr, nullptr);  // stays open until this program ends, by itself or not
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (group && SetInformationJobObject(group, JobObjectExtendedLimitInformation, &limits, sizeof limits)) AssignProcessToJobObject(group, made.hProcess);
        AllowSetForegroundWindow(made.dwProcessId);
    }
    ResumeThread(made.hThread);
    WaitForSingleObject(made.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(made.hProcess, &code);
    return static_cast<int>(code);
}

Text quoted(const Text &path) { return L"\"" + path + L"\""; }
}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    const Text root = own_folder(), port = root + L"native\\ps2-native-recomp", words = words_behind();
    const Text game = port + L"\\build\\native-dw4ce\\DW4CompleteEdition.exe", files = port + L"\\games\\dw4ce";
    if (words.rfind(L"--prepare", 0) == 0) {  // RecompLauncher makes the game with this: no window, no question
        const Text python = port + L"\\tools\\portable\\python\\python.exe";
        return run(python, quoted(python) + L" -I -X utf8 " + quoted(root + L"native\\setup.py") + L" " + words, root, CREATE_NO_WINDOW, true);
    }
    if (!there(game)) {  // not set up yet: the launcher does that
        const Text launcher = root + L"Dynasty Warriors 4 Complete Edition.cmd";
        if (!there(launcher) || !there(root + L"native\\launcher\\launcher.ps1"))
            return say(L"The rest of the files is missing here. Unpack the whole zip file first: right-click it, choose \"Extract All\", and start this program from the new folder.\n\n"
                       L"For Steam, choose this program where it lies. Do not copy it somewhere else.");
        const Text cmd = variable(L"SystemRoot") + L"\\System32\\cmd.exe";
        return run(cmd, quoted(cmd) + L" /d /c \"" + quoted(launcher) + L"\"", root, CREATE_NO_WINDOW, false);
    }

    Text xl = root + L"Dynasty Warriors 4 - Xtreme Legends (USA).iso", empires = root + L"Dynasty Warriors 4 - Empires (USA).iso";
    read_discs(root + L"native\\discs.txt", xl, empires);
    picked(L"DW4_DISC", xl);
    picked(L"DW4_DISC_EMPIRES", empires);
    if (!there(xl))
        return say(L"This disc image is not there any more:\n\n" + xl + L"\n\nPut it back, or start \"Dynasty Warriors 4 Complete Edition\" to say where it is now.");

    // what these mean stands in the .cmd
    SetEnvironmentVariableW(L"PS2_WINDOW_TITLE", L"Dynasty Warriors 4 Complete Edition");
    SetEnvironmentVariableW(L"PS2_EE_LIVE_BG", L"0");
    SetEnvironmentVariableW(L"PS2_QOS", L"1");
    SetEnvironmentVariableW(L"PS2_TILE_THREAD", L"1");
    SetEnvironmentVariableW(L"PS2_GPU_SUBMIT_THREAD", L"1");
    SetEnvironmentVariableW(L"PS2_VU_RECORD", (files + L"\\vu1").c_str());
    SetEnvironmentVariableW(L"PS2_VU0_RECORD", (files + L"\\vu0").c_str());

    const Text data = variable(L"RECOMPLAUNCHER_DATA"), saves = data.empty() ? root + L"native\\saves" : data + L"\\saves";
    SHCreateDirectoryExW(nullptr, saves.c_str(), nullptr);
    Text command = quoted(game) + L" " + quoted(files + L"\\core.elf") + L" --window --disc " + quoted(xl);
    if (there(empires)) command += L" --third-disc " + quoted(empires);
    command += L" --game-dir " + quoted(files) + L" --memcard " + quoted(saves + L"\\dw4ce.ps2");
    if (!lstrcmpiW(variable(L"RECOMPLAUNCHER_MODE").c_str(), L"bigpicture")) command += L" --fullscreen";
    if (!words.empty()) command += L" " + words;
    return run(game, command, root, 0, true);
}
