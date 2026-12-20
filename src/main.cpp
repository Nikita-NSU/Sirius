#include "main.h"
#include "session.h"

#include <fstream>
#include <iostream>
#include <stdexcept>

namespace Sirius {
void RunScript(const std::filesystem::path& iFileName)
{
    if (iFileName.extension() != ".sirius" && iFileName.extension() != ".sql") {
        throw std::runtime_error("Expected a .sirius or .sql script");
    }
    std::ifstream file(iFileName);
    if (!file) { throw std::runtime_error("Cannot open script"); }
    Session session;
    std::string line;
    while (std::getline(file, line)) { session.ProcessLine(line, false); }
    if (file.bad()) { throw std::runtime_error("Script read failure"); }
    session.Finish();
}

void RunConsole()
{
    Session session;
    std::cout << "Sirius 1.4 | .help for commands | SAVE; or SAVE BINARY; to persist changes\n";
    std::string line;
    while (true) {
        std::cout << (session.HasPendingStatement() ? "   ...> " : "sirius> ") << std::flush;
        if (!std::getline(std::cin, line)) { break; }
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
        session.ProcessLine(line, true);
    }
    if (std::cin.bad()) { throw std::runtime_error("Console read failure"); }
    session.Finish();
}
}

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
