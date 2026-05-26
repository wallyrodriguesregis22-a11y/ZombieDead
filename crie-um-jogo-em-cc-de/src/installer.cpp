#define NOMINMAX
#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shellapi.h>

#include <string>

namespace {

constexpr int kGamePayloadResourceId = 101;
constexpr wchar_t kAppName[] = L"Zombie Deadline FPS";
constexpr wchar_t kAppId[] = L"ZombieDeadlineFPS";
constexpr wchar_t kPublisher[] = L"Wallacy";
constexpr wchar_t kVersion[] = L"1.0.0";

[[nodiscard]] std::wstring Quote(std::wstring value) {
    return L"\"" + value + L"\"";
}

[[nodiscard]] bool HasArg(const wchar_t* commandLine, const wchar_t* argument) {
    return commandLine != nullptr && std::wstring(commandLine).find(argument) != std::wstring::npos;
}

[[nodiscard]] std::wstring KnownFolder(REFKNOWNFOLDERID folderId) {
    PWSTR rawPath = nullptr;
    if (FAILED(SHGetKnownFolderPath(folderId, 0, nullptr, &rawPath))) {
        return {};
    }

    std::wstring path(rawPath);
    CoTaskMemFree(rawPath);
    return path;
}

[[nodiscard]] std::wstring EnvironmentPath(const wchar_t* name) {
    wchar_t buffer[MAX_PATH]{};
    const DWORD size = GetEnvironmentVariableW(name, buffer, MAX_PATH);
    return size > 0 && size < MAX_PATH ? std::wstring(buffer, size) : std::wstring{};
}

[[nodiscard]] std::wstring InstallDirectory() {
    std::wstring localAppData = KnownFolder(FOLDERID_LocalAppData);
    if (localAppData.empty()) {
        localAppData = EnvironmentPath(L"LOCALAPPDATA");
    }
    return localAppData + L"\\Programs\\" + kAppId;
}

[[nodiscard]] bool EnsureDirectory(const std::wstring& path) {
    const int result = SHCreateDirectoryExW(nullptr, path.c_str(), nullptr);
    return result == ERROR_SUCCESS || result == ERROR_ALREADY_EXISTS || result == ERROR_FILE_EXISTS;
}

[[nodiscard]] bool ExtractGameExecutable(const std::wstring& targetPath) {
    HRSRC resource = FindResourceW(nullptr, MAKEINTRESOURCEW(kGamePayloadResourceId), RT_RCDATA);
    if (resource == nullptr) {
        return false;
    }

    HGLOBAL loaded = LoadResource(nullptr, resource);
    const DWORD size = SizeofResource(nullptr, resource);
    const void* bytes = LockResource(loaded);
    if (loaded == nullptr || bytes == nullptr || size == 0) {
        return false;
    }

    HANDLE file = CreateFileW(targetPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }

    DWORD written = 0;
    const BOOL ok = WriteFile(file, bytes, size, &written, nullptr);
    CloseHandle(file);
    return ok && written == size;
}

[[nodiscard]] std::wstring CurrentModulePath() {
    std::wstring path(MAX_PATH, L'\0');
    DWORD size = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    while (size == path.size()) {
        path.resize(path.size() * 2);
        size = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    }
    path.resize(size);
    return path;
}

[[nodiscard]] bool CreateShortcut(
    const std::wstring& shortcutPath,
    const std::wstring& targetPath,
    const std::wstring& workingDirectory,
    const std::wstring& arguments = {}) {
    IShellLinkW* link = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link));
    if (FAILED(hr)) {
        return false;
    }

    link->SetPath(targetPath.c_str());
    link->SetWorkingDirectory(workingDirectory.c_str());
    link->SetDescription(kAppName);
    if (!arguments.empty()) {
        link->SetArguments(arguments.c_str());
    }

    IPersistFile* persistFile = nullptr;
    hr = link->QueryInterface(IID_PPV_ARGS(&persistFile));
    if (SUCCEEDED(hr)) {
        hr = persistFile->Save(shortcutPath.c_str(), TRUE);
        persistFile->Release();
    }

    link->Release();
    return SUCCEEDED(hr);
}

void SetRegistryString(HKEY key, const wchar_t* name, const std::wstring& value) {
    RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
        static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
}

void SetRegistryDword(HKEY key, const wchar_t* name, DWORD value) {
    RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
}

void RegisterUninstallEntry(
    const std::wstring& installDir,
    const std::wstring& gamePath,
    const std::wstring& uninstallerPath) {
    const std::wstring keyPath = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\" + std::wstring(kAppId);
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, keyPath.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr) != ERROR_SUCCESS) {
        return;
    }

    SetRegistryString(key, L"DisplayName", kAppName);
    SetRegistryString(key, L"DisplayVersion", kVersion);
    SetRegistryString(key, L"Publisher", kPublisher);
    SetRegistryString(key, L"InstallLocation", installDir);
    SetRegistryString(key, L"DisplayIcon", gamePath);
    SetRegistryString(key, L"UninstallString", Quote(uninstallerPath) + L" /uninstall");
    SetRegistryString(key, L"QuietUninstallString", Quote(uninstallerPath) + L" /uninstall /quiet");
    SetRegistryDword(key, L"NoModify", 1);
    SetRegistryDword(key, L"NoRepair", 1);
    SetRegistryDword(key, L"EstimatedSize", 2048);
    RegCloseKey(key);
}

void DeleteUninstallEntry() {
    const std::wstring keyPath = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\" + std::wstring(kAppId);
    RegDeleteTreeW(HKEY_CURRENT_USER, keyPath.c_str());
}

[[nodiscard]] std::wstring StartMenuFolder() {
    return KnownFolder(FOLDERID_Programs) + L"\\" + kAppName;
}

[[nodiscard]] std::wstring DesktopShortcutPath() {
    return KnownFolder(FOLDERID_Desktop) + L"\\" + kAppName + L".lnk";
}

void RemoveShortcuts() {
    DeleteFileW(DesktopShortcutPath().c_str());

    const std::wstring startFolder = StartMenuFolder();
    DeleteFileW((startFolder + L"\\" + kAppName + L".lnk").c_str());
    DeleteFileW((startFolder + L"\\Desinstalar " + kAppName + L".lnk").c_str());
    RemoveDirectoryW(startFolder.c_str());
}

int Fail(const std::wstring& message, bool quiet) {
    if (!quiet) {
        MessageBoxW(nullptr, message.c_str(), L"Instalador", MB_ICONERROR | MB_OK);
    }
    return 1;
}

int Install(bool quiet) {
    const std::wstring installDir = InstallDirectory();
    if (installDir.empty() || !EnsureDirectory(installDir)) {
        return Fail(L"Nao foi possivel criar a pasta de instalacao.", quiet);
    }

    const std::wstring gamePath = installDir + L"\\ZombieDeadlineFPS.exe";
    const std::wstring uninstallerPath = installDir + L"\\Uninstall.exe";

    if (!ExtractGameExecutable(gamePath)) {
        return Fail(L"Nao foi possivel extrair o jogo para a pasta de instalacao.", quiet);
    }

    CopyFileW(CurrentModulePath().c_str(), uninstallerPath.c_str(), FALSE);

    const std::wstring startFolder = StartMenuFolder();
    (void)EnsureDirectory(startFolder);
    (void)CreateShortcut(startFolder + L"\\" + kAppName + L".lnk", gamePath, installDir);
    (void)CreateShortcut(startFolder + L"\\Desinstalar " + kAppName + L".lnk", uninstallerPath, installDir, L"/uninstall");
    (void)CreateShortcut(DesktopShortcutPath(), gamePath, installDir);
    RegisterUninstallEntry(installDir, gamePath, uninstallerPath);

    if (!quiet) {
        const int answer = MessageBoxW(nullptr,
            L"Zombie Deadline FPS foi instalado com sucesso.\n\nDeseja abrir o jogo agora?",
            L"Instalador",
            MB_ICONINFORMATION | MB_YESNO);
        if (answer == IDYES) {
            ShellExecuteW(nullptr, L"open", gamePath.c_str(), nullptr, installDir.c_str(), SW_SHOWNORMAL);
        }
    }

    return 0;
}

int Uninstall(bool quiet) {
    const std::wstring installDir = InstallDirectory();
    RemoveShortcuts();
    DeleteUninstallEntry();

    const std::wstring command = L"/c timeout /t 1 /nobreak >nul & rmdir /s /q " + Quote(installDir);
    ShellExecuteW(nullptr, L"open", L"cmd.exe", command.c_str(), nullptr, SW_HIDE);

    if (!quiet) {
        MessageBoxW(nullptr, L"Zombie Deadline FPS foi removido.", L"Desinstalador", MB_ICONINFORMATION | MB_OK);
    }

    return 0;
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR commandLine, int) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    const bool quiet = HasArg(commandLine, L"/quiet");
    const int result = HasArg(commandLine, L"/uninstall")
        ? Uninstall(quiet)
        : Install(quiet);

    CoUninitialize();
    return result;
}
