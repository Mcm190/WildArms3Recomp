#pragma once
// The system's own window for choosing a file or a folder.
#include <atomic>
#include <memory>
#include <mutex>
#include <string>

namespace wa3 {

struct FileDialog {
    std::atomic<bool> finished{false};
    bool available = true;  // read both once `finished`
    std::string path;       // empty: nothing was chosen
};
// Returns at once; the dialog runs on a thread of its own.
std::shared_ptr<FileDialog> open_dialog(bool folder, const std::string &title, const std::string &start);

}  // namespace wa3
