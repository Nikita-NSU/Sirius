// Объект одного сеанса. Хранит состояние ввода, выбранную базу и настройки времени выполнения.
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

    // Менеджер баз сохраняется между выполняемыми командами.
    DatabaseManager _manager;
    // Буфер ещё не законченной команды.
    std::string _command;
    // Текущая открытая кавычка; нулевой символ означает, что мы вне строки.
    char _quote = '\0';
    // Номер входной строки и начала команды для диагностики.
    int _currentLine = 1;
    int _commandStartLine = 1;
    // Флаг измерения времени выполнения.
    bool _timer = false;
};
