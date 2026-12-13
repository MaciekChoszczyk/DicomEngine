#pragma once

#include <filesystem>
#include <optional>

class FileDialog {
public:
    static std::optional<std::filesystem::path> openFolder();
    static std::optional<std::filesystem::path> openFile();
};