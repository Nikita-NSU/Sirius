// Интерфейс синтаксического анализатора. Для каждого вида SQL-команды есть свой метод разбора.
#pragma once

#include "core.h"
#include "queryExecutor.h"
#include "tokenizer.h"
#include "databaseManager.h"

class Parser
{
public:
    Parser(const std::string& iInput, const int iStartLine);
    void Parse(DatabaseManager& ioManager);

private:
    // Базовые операции чтения потока токенов.
    void Advance();
    bool Match(const TokenType iType) const;
    void Consume(const TokenType iExpected);
    // Обработчики отдельных видов команд.
    void ParseUse(DatabaseManager& ioManager);
    void ParseCreate(DatabaseManager& ioManager);
    void ParseDrop(DatabaseManager& ioManager);
    void ParseShow(DatabaseManager& ioManager);
    void ParseInsert(DatabaseManager& ioManager);
    void ParseAlter(DatabaseManager& ioManager);
    void ParseSelect(DatabaseManager& ioManager);
    // Разбор элементов списка SELECT.
    Projection ParseProjection();
    // Иерархия функций разбора WHERE учитывает приоритет AND над OR.
    std::unique_ptr<Expression> ParseExpression(const Table* ipTable, const int iDepth = 0);
    std::unique_ptr<Expression> ParseAnd(const Table* ipTable, const int iDepth);
    std::unique_ptr<Expression> ParsePredicate(const Table* ipTable, const int iDepth);
    void ParseExplain(DatabaseManager& ioManager);
    void ParseUpdate(DatabaseManager& ioManager);
    void ParseDelete(DatabaseManager& ioManager);
    void ParseTruncate(DatabaseManager& ioManager);
    Table ParseJoin(Database* ipDb, const Table* ipTable1);
    void ParseRename(DatabaseManager& ioManager);
    void ParseShowTables(DatabaseManager& ioManager);
    void ParseShowDatabases(DatabaseManager& ioManager);
    void ParseShowColumns(DatabaseManager& ioManager);
    // Разбор типов, литералов и числового параметра LIMIT.
    DataType ParseDataType();
    Cell ParseValue();
    int ParseLimitValue();

    // Источник токенов для текущей команды.
    Tokenizer _tokenizer;
    // Токен, который анализируется в данный момент.
    Token _current;
};
