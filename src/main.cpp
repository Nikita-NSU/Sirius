// Точка входа: выбирает интерактивную консоль или выполнение файла SQL. Саму обработку запросов делегирует Session.
#include "main.h"
#include "session.h"

#include <fstream>
#include <iostream>
#include <stdexcept>

namespace Sirius {
// В режиме файла создаём один Session на весь сценарий, чтобы команды использовали одну активную базу.
void RunScript(const std::filesystem::path& iFileName)
{
    if (iFileName.extension() != ".sirius" && iFileName.extension() != ".sql") {
        throw std::runtime_error("Expected a .sirius or .sql script");
    }
    std::ifstream file(iFileName);
    if (!file) { throw std::runtime_error("Cannot open script"); }
    Session session;
    std::string line;
    // Передаём каждую строку в Session; завершённые команды выполняются при встрече точки с запятой.
    while (std::getline(file, line)) { session.ProcessLine(line, false); }
    if (file.bad()) { throw std::runtime_error("Script read failure"); }
    session.Finish();
}

// Интерактивная консоль: читает команды пользователя до выхода или конца потока.
void RunConsole()
{
    Session session;
    std::cout << "Sirius 1.4 | .help for commands | SAVE; or SAVE BINARY; to persist changes\n";
    std::string line;
    while (true) {
        // Если предыдущая команда не завершена, показываем приглашение продолжения ввода.
        std::cout << (session.HasPendingStatement() ? "   ...> " : "sirius> ") << std::flush;
        if (!std::getline(std::cin, line)) { break; }
        // Служебные команды с точкой допустимы только между SQL-командами.
        if (!session.HasPendingStatement()) {
            if (line == ".exit" || line == ".quit") { break; }
            if (line == ".help") {
                std::cout << "Enter SQL statements ending in ;\n.help .exit .quit .timer on .timer off\n"
                          << "SAVE; persists the active database; SAVE BINARY; migrates to .sdb; LOAD; reloads it.\nBEGIN; COMMIT; ROLLBACK; (single database, DML only).\n";
                continue;
            }
            if (line == ".timer on" || line == ".timer off") {
                session.SetTimer(line == ".timer on");
                continue;
            }
        }
        // true: ошибки отдельного SQL-запроса выводятся, но консоль продолжает работу.
        session.ProcessLine(line, true);
    }
    if (std::cin.bad()) { throw std::runtime_error("Console read failure"); }
    session.Finish();
}
}

// argc — число аргументов запуска, argv — их значения. 0 означает успех, 1 — ошибку.
int main(const int iArgc, char* ipArgv[])
{
    try {
        if (iArgc == 1) { Sirius::RunConsole(); }
        else if (iArgc == 2) { Sirius::RunScript(ipArgv[1]); }
        else { throw std::runtime_error("Usage: sirius [script.sirius|script.sql]"); }
        return 0;
    } catch (const std::exception& iError) {
        std::cerr << iError.what() << '\n';
        return 1;
    }
}
