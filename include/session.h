#pragma once

#include "databaseManager.h"

#include <string>

// Owns the database selection and splits input into complete statements.
class Session
{
public:
    void ProcessLine(const std::string& iLine, const bool iInteractive);
    bool HasPendingStatement() const;
    void Finish() const;
    void SetTimer(const bool iEnabled);

private:
    void ExecuteStatement(const bool iInteractive);

    DatabaseManager _manager;
    std::string _command;
    char _quote = '\0';
    int _currentLine = 1;
    int _commandStartLine = 1;
    bool _timer = false;
};
