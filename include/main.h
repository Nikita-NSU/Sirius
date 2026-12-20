#pragma once

#include <filesystem>

namespace Sirius {
    void RunScript(const std::filesystem::path& iFileName);
    void RunConsole();
}
