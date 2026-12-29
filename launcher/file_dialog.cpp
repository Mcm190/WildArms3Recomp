#include "file_dialog.hpp"

#include "ps2/os.hpp"

#include <cstdio>
#include <filesystem>
#include <thread>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace wa3 {
namespace {

#ifdef _WIN32
void ask(FileDialog &d, bool folder, const std::string &title, const std::string &start) {
    const auto wide = [](const std::string &s) { return ps2::os::path(s).wstring(); };
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE))) {
        d.available = false;
        return;
    }
    IFileOpenDialog *dialog = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
        dialog->SetTitle(wide(title).c_str());
        DWORD options = 0;
        dialog->GetOptions(&options);
        dialog->SetOptions(options | FOS_FORCEFILESYSTEM | (folder ? FOS_PICKFOLDERS : FOS_FILEMUSTEXIST));
        const COMDLG_FILTERSPEC kinds[] = {{L"Disc images", L"*.iso;*.chd"}, {L"All files", L"*.*"}};
        if (!folder) dialog->SetFileTypes(2, kinds);
        IShellItem *item = nullptr;
        if (!start.empty() && SUCCEEDED(SHCreateItemFromParsingName(ps2::os::path(start).make_preferred().c_str(), nullptr, IID_PPV_ARGS(&item)))) {
            dialog->SetFolder(item);
            item->Release();
        }
        if (SUCCEEDED(dialog->Show(nullptr)) && SUCCEEDED(dialog->GetResult(&item))) {
            PWSTR name = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &name))) d.path = ps2::os::utf8(name), CoTaskMemFree(name);
            item->Release();
        }
        dialog->Release();
    } else d.available = false;
    CoUninitialize();
}
#else
std::string quoted(const std::string &s) {
    std::string out = "'";
    for (char c : s) out += c == '\'' ? std::string("'\\''") : std::string(1, c);
    return out + "'";
}

bool on_path(const std::string &program) {
    const std::string path = ps2::os::env("PATH");
    for (std::size_t at = 0; at <= path.size();) {
        const std::size_t end = std::min(path.find(':', at), path.size());
        if (end > at && access((path.substr(at, end - at) + "/" + program).c_str(), X_OK) == 0) return true;
        at = end + 1;
    }
    return false;
}

void ask(FileDialog &d, bool folder, const std::string &title, const std::string &start) {
    const bool kde = ps2::os::env("XDG_CURRENT_DESKTOP").find("KDE") != std::string::npos, k = on_path("kdialog"), z = on_path("zenity");
    if ((!k && !z) || ps2::os::env("XDG_CURRENT_DESKTOP") == "gamescope") {
        d.available = false;
        return;
    }
    std::string command = "env -u LD_LIBRARY_PATH ";  // an AppImage's own libraries are not for it
    if (k && (kde || !z))
        command += "kdialog --title " + quoted(title) + (folder ? " --getexistingdirectory " + quoted(start) : " --getopenfilename " + quoted(start) + " " + quoted("Disc images (*.iso *.ISO *.chd *.CHD);;All files (*)"));
    else
        command += "zenity --file-selection --title=" + quoted(title) + " --filename=" + quoted(start + "/") + (folder ? " --directory" : " --file-filter='Disc images | *.iso *.ISO *.chd *.CHD' --file-filter='All files | *'");
    std::FILE *f = popen((command + " 2>/dev/null").c_str(), "r");
    if (!f) {
        d.available = false;
        return;
    }
    char part[512];
    while (std::fgets(part, sizeof part, f)) d.path += part;
    const int status = pclose(f);
    while (!d.path.empty() && d.path.back() == '\n') d.path.pop_back();
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        d.path.clear();
        if (!WIFEXITED(status) || WEXITSTATUS(status) > 1) d.available = false;  // 1: the player closed it
    }
}
#endif

}  // namespace

std::shared_ptr<FileDialog> open_dialog(bool folder, const std::string &title, const std::string &start) {
    auto d = std::make_shared<FileDialog>();
    std::thread([d, folder, title, start] {
        ask(*d, folder, title, start);
        d->finished = true;
    }).detach();
    return d;
}

}  // namespace wa3
