// Интерфейс запуска программы: режим сценария и режим консоли. Реализация находится в main.cpp.
#pragma once

#include <filesystem>

namespace Sirius {
    void RunScript(const std::filesystem::path& iFileName);
    void RunConsole();
}
