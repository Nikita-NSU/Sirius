// Синтаксический анализ SQL. Parser получает токены, проверяет их порядок, уточняет имена столбцов и передаёт запросы исполнителю.
#include "parser.h"
#include "helper.h"
#include "error.h"
#include "binaryStorage.h"

#include <algorithm>
#include <filesystem>
#include <iostream>
#include <unordered_map>
#include <cmath>
#include <stdexcept>
#include <tuple>

// Создаём лексический анализатор и сразу загружаем первый токен команды.
Parser::Parser(const std::string& iInput, const int iStartLine) : _tokenizer(iInput, iStartLine)
{
    _current = _tokenizer.NextToken();
}

// Переход к следующему токену.
void Parser::Advance()
{
    _current = _tokenizer.NextToken();
}

// Проверка типа текущего токена без продвижения вперёд.
bool Parser::Match(const TokenType iType) const
{
    return _current.GetType() == iType;
}

// Ожидаем обязательный токен; если он отсутствует, сообщаем позицию синтаксической ошибки.
void Parser::Consume(const TokenType iExpected)
{
    if (!Match(iExpected)) {
        throw SyntaxException(SyntaxError::UNEXPECTED_TOKEN, _current.GetLine(), _current.GetColumn(), _current.GetLexeme(), ConvertTokenTypeToString(iExpected));
    }
    Advance();
    return;
}

// Распознаём поддерживаемые типы столбцов и преобразуем токен в DataType.
DataType Parser::ParseDataType()
{
    if (Match(TokenType::TOK_INT)) {
        Advance();
        return DataType::INT;
    }

    if (Match(TokenType::TOK_DOUBLE)) {
        Advance();
        return DataType::DOUBLE;
    }

    if (Match(TokenType::TOK_STRING_TYPE)) {
        Advance();
        return DataType::STRING;
    }

    if (Match(TokenType::TOK_BOOL)) {
        Advance();
        return DataType::BOOL;
    }

    throw SyntaxException(SyntaxError::UNRECOGNIZED_DATA_TYPE, _current.GetLine(), _current.GetColumn(), _current.GetLexeme(), "");
}

// Разбираем SQL-литерал: число, строку, TRUE, FALSE или NULL. Для чисел различаем INT и DOUBLE.
Cell Parser::ParseValue()
{
    if (Match(TokenType::TOK_NUMBER)) {
        std::string num = _current.GetLexeme();
        Advance();

        try {
            if (num.find_first_of(".eE") != std::string::npos) {
                const double value = std::stod(num);
                if (!std::isfinite(value)) { throw std::out_of_range("nonfinite"); }
                return Cell(value);
            }
            return Cell(std::stoi(num));
        } catch (const std::exception&) {
            throw TypeException(TypeError::INVALID_NUMERIC_LITERAL, _current.GetLine(), _current.GetColumn(), num, "");
        }
    }

    if (Match(TokenType::TOK_STRING)) {
        std::string str = _current.GetLexeme();
        Advance();

        return Cell(str);
    }

    if (Match(TokenType::TOK_TRUE)) {
        Advance();
        return Cell(true);
    }

    if (Match(TokenType::TOK_FALSE)) {
        Advance();
        return Cell(false);
    }
    if (Match(TokenType::TOK_NULL)) {
        Advance();
        return Cell();
    }

    throw SyntaxException(SyntaxError::UNRECOGNIZED_VALUE, _current.GetLine(), _current.GetColumn(), _current.GetLexeme(), "");
}

// LIMIT требует целое неотрицательное число.
int Parser::ParseLimitValue()
{
    Consume(TokenType::TOK_LIMIT);
    Cell cLimit = ParseValue();

    if (!cLimit.IsInt()) {
        throw TypeException(TypeError::LIMIT_NOT_INT, _current.GetLine(), _current.GetColumn(), _current.GetLexeme(), "");
    }

    int limit = cLimit.GetInt();

    if (limit < 0) {
        throw TypeException(TypeError::NEGATIVE_LIMIT, _current.GetLine(), _current.GetColumn(), _current.GetLexeme(), "");
    }

    return limit;
}

// Строим лист дерева выражений: номер столбца, оператор и значение. Скобки запускают рекурсивный разбор.
std::unique_ptr<Expression> Parser::ParsePredicate(const Table* ipTable, const int iDepth)
{
    // Ограничиваем глубину вложенности скобок, чтобы сложное выражение не переполнило стек.
    if (iDepth > 128) { throw std::runtime_error("Expression nesting limit"); }
    if (Match(TokenType::TOK_LPAREN)) {
        Advance(); auto pExpression = ParseExpression(ipTable, iDepth + 1); Consume(TokenType::TOK_RPAREN); return pExpression;
    }
    // Умный указатель владеет узлом дерева и автоматически освобождает память.
    auto pNode = std::make_unique<Expression>();
    const auto column = _current.GetLexeme(); Consume(TokenType::TOK_IDENTIFIER);
    // Разрешаем имя в числовой номер столбца один раз, а не для каждой строки.
    pNode->column = GetColumnIndex(ipTable, column);
    if (pNode->column < 0) { throw std::runtime_error("Unknown column: " + column); }
    pNode->op = _current.GetType();
    // IS NULL и IS NOT NULL не требуют обычного значения правого операнда.
    if (Match(TokenType::TOK_IS)) {
        Advance(); if (Match(TokenType::TOK_NOT)) { pNode->op = TokenType::TOK_NOT; Advance(); }
        Consume(TokenType::TOK_NULL); return pNode;
    }
    if (!CheckOperator(pNode->op)) { throw std::runtime_error("Expected comparison operator"); }
    Advance(); pNode->value = ParseValue();
    const auto type = ipTable->GetColumnType(pNode->column);
    if (pNode->op == TokenType::TOK_LIKE && (type != DataType::STRING || !pNode->value.IsString())) { throw std::runtime_error("LIKE requires strings"); }
    if (!pNode->value.IsNull() && type != pNode->value.GetType() && !((type == DataType::INT || type == DataType::DOUBLE) && (pNode->value.IsInt() || pNode->value.IsDouble()))) { throw std::runtime_error("Incompatible comparison types: " + column); }
    return pNode;
}
// Объединяем предикаты операциями AND; они имеют больший приоритет, чем OR.
std::unique_ptr<Expression> Parser::ParseAnd(const Table* ipTable, const int iDepth)
{
    // Сначала читаем левую часть, затем присоединяем по одному правому предикату.
    auto pLeft = ParsePredicate(ipTable, iDepth);
    int count = 0;
    while (Match(TokenType::TOK_AND)) {
        if (++count > 128) { throw std::runtime_error("Expression length limit"); }
        Advance(); auto pNode = std::make_unique<Expression>(); pNode->op = TokenType::TOK_AND;
        pNode->pLeft = std::move(pLeft); pNode->pRight = ParsePredicate(ipTable, iDepth); pLeft = std::move(pNode);
    }
    return pLeft;
}
// Верхний уровень разбора WHERE: объединяет AND-выражения через OR.
std::unique_ptr<Expression> Parser::ParseExpression(const Table* ipTable, const int iDepth)
{
    // На этом уровне целое AND-выражение считается одним операндом OR.
    auto pLeft = ParseAnd(ipTable, iDepth);
    int count = 0;
    while (Match(TokenType::TOK_OR)) {
        if (++count > 128) { throw std::runtime_error("Expression length limit"); }
        Advance(); auto pNode = std::make_unique<Expression>(); pNode->op = TokenType::TOK_OR;
        pNode->pLeft = std::move(pLeft); pNode->pRight = ParseAnd(ipTable, iDepth); pLeft = std::move(pNode);
    }
    return pLeft;
}
// EXPLAIN показывает предполагаемый способ поиска, не выполняя SELECT.
void Parser::ParseExplain(DatabaseManager& ioManager)
{
    Consume(TokenType::TOK_EXPLAIN); Consume(TokenType::TOK_SELECT);
    std::vector<Projection> projections;
    if (Match(TokenType::TOK_STAR)) { Advance(); }
    else {
        do { projections.push_back(ParseProjection()); if (!Match(TokenType::TOK_COMMA)) { break; } Advance(); } while (true);
    }
    Consume(TokenType::TOK_FROM);
    const auto name = _current.GetLexeme(); Consume(TokenType::TOK_IDENTIFIER);
    const auto* pTable = ioManager.GetCurrentDatabase()->GetTable(name); CheckNotNull(pTable, name);
    for (const auto& projection : projections) { if (projection.column != "*" && GetColumnIndex(pTable, projection.column) < 0) { throw std::runtime_error("Unknown column: " + projection.column); } }
    std::unique_ptr<Expression> pExpression;
    if (Match(TokenType::TOK_WHERE)) { Advance(); pExpression = ParseExpression(pTable); }
    Consume(TokenType::TOK_SEMICOLON);
    std::cout << "Query plan: " << QueryExecutor::Explain(*pTable, pExpression.get()) << "\n";
}

// Главный диспетчер: по первому токену выбираем метод разбора SQL-команды.
void Parser::Parse(DatabaseManager& ioManager)
{
    switch (_current.GetType()) {
        case TokenType::TOK_EXPLAIN : ParseExplain(ioManager); break;
        case TokenType::TOK_CREATE : ParseCreate(ioManager); break;
        case TokenType::TOK_DROP : ParseDrop(ioManager); break;
        case TokenType::TOK_USE : ParseUse(ioManager); break;
        case TokenType::TOK_SHOW : ParseShow(ioManager); break;
        case TokenType::TOK_ALTER : ParseAlter(ioManager); break;
        case TokenType::TOK_INSERT : ParseInsert(ioManager); break;
        case TokenType::TOK_SELECT : ParseSelect(ioManager); break;
        case TokenType::TOK_UPDATE : ParseUpdate(ioManager); break;
        case TokenType::TOK_DELETE : ParseDelete(ioManager); break;
        case TokenType::TOK_TRUNCATE : ParseTruncate(ioManager); break;
        case TokenType::TOK_RENAME : ParseRename(ioManager); break;

        // SAVE выбирает текстовый формат по умолчанию или бинарный после слова BINARY.
        case TokenType::TOK_SAVE   : {
            Database* pDb = ioManager.GetCurrentDatabase();
            if (!pDb) {
                throw RuntimeException(RuntimeError::NO_DATABASE_SELECTED, _current.GetLine(), _current.GetColumn(), _current.GetLexeme(), "");
            }

            Advance();
            const bool binary = Match(TokenType::TOK_BINARY);
            if (binary) { Advance(); }
            Consume(TokenType::TOK_SEMICOLON);
            if (binary) { BinaryStorage::Save(*pDb); } else { pDb->SaveDatabase(); }
            break;
        }

        // LOAD восстанавливает состояние выбранной базы с диска.
        case TokenType::TOK_LOAD   : {
            Database* pDb = ioManager.GetCurrentDatabase();
            if (!pDb) {
                throw RuntimeException(RuntimeError::NO_DATABASE_SELECTED, _current.GetLine(), _current.GetColumn(), _current.GetLexeme(), "");
            }

            Advance();
            Consume(TokenType::TOK_SEMICOLON);
            pDb->LoadDatabase();
            break;
        }

        default : throw SyntaxException(SyntaxError::UNKNOWN_COMMAND, _current.GetLine(), _current.GetColumn(), _current.GetLexeme(), "");
    }
}

// CREATE создаёт базу, индекс или таблицу. Сначала разбираем схему и ограничения, затем применяем их.
void Parser::ParseCreate(DatabaseManager& ioManager)
{
    Consume(TokenType::TOK_CREATE);

    if (Match(TokenType::TOK_INDEX)) {
        Advance();
        const auto name = _current.GetLexeme(); Consume(TokenType::TOK_IDENTIFIER);
        Consume(TokenType::TOK_ON);
        const auto table = _current.GetLexeme(); Consume(TokenType::TOK_IDENTIFIER);
        Consume(TokenType::TOK_LPAREN);
        const auto column = _current.GetLexeme(); Consume(TokenType::TOK_IDENTIFIER);
        Consume(TokenType::TOK_RPAREN); Consume(TokenType::TOK_SEMICOLON);
        ioManager.GetCurrentDatabase()->CreateIndex(name, table, column);
        return;
    }
    if (Match(TokenType::TOK_DATABASE)) {
        Consume(TokenType::TOK_DATABASE);

        std::string dbName = _current.GetLexeme();
        Consume(TokenType::TOK_IDENTIFIER);
        Consume(TokenType::TOK_SEMICOLON);

        ioManager.CreateDatabase(dbName);
        return;
    }

    if (Match(TokenType::TOK_TABLE)) {
        Consume(TokenType::TOK_TABLE);

        Database* pDb = ioManager.GetCurrentDatabase();
        if (!pDb) { throw std::runtime_error("No database selected"); }

        std::string tableName = _current.GetLexeme();
        Consume(TokenType::TOK_IDENTIFIER);

        // Временный вектор позволяет проверить всю схему до её создания.
        std::vector<Column> columns;
        bool hasPrimary = false;
        // Каждое описание ссылки хранит исходный столбец, имя целевой таблицы и имя целевого столбца.
        std::vector<std::tuple<std::string,std::string,std::string>> references;
        Consume(TokenType::TOK_LPAREN);

        do {
            if (Match(TokenType::TOK_FOREIGN)) {
                Advance(); Consume(TokenType::TOK_KEY); Consume(TokenType::TOK_LPAREN);
                const auto column = _current.GetLexeme(); Consume(TokenType::TOK_IDENTIFIER); Consume(TokenType::TOK_RPAREN);
                Consume(TokenType::TOK_REFERENCES);
                const auto parent = _current.GetLexeme(); Consume(TokenType::TOK_IDENTIFIER); Consume(TokenType::TOK_LPAREN);
                const auto target = _current.GetLexeme(); Consume(TokenType::TOK_IDENTIFIER); Consume(TokenType::TOK_RPAREN);
                references.emplace_back(column, parent, target);
                if (!Match(TokenType::TOK_COMMA)) { break; } Advance(); continue;
            }
            const std::string columnName = _current.GetLexeme();
            Consume(TokenType::TOK_IDENTIFIER);
            if (std::any_of(columns.begin(), columns.end(), [&](const Column& iColumn) { return iColumn.GetName() == columnName; })) {
                throw std::runtime_error("Duplicate column: " + columnName);
            }
            const DataType type = ParseDataType();
            // Собираем ограничения столбца после его типа; единственный PRIMARY KEY разрешён на таблицу.
            bool primary = false, unique = false, notNull = false;
            while (true) {
                if (Match(TokenType::TOK_PRIMARY) && !primary && !hasPrimary) {
                    Advance(); Consume(TokenType::TOK_KEY); primary = true; hasPrimary = true;
                } else if (Match(TokenType::TOK_UNIQUE) && !unique) {
                    Advance(); unique = true;
                } else if (Match(TokenType::TOK_NOT) && !notNull) {
                    Advance(); Consume(TokenType::TOK_NULL); notNull = true;
                } else { break; }
            }
            columns.emplace_back(columnName, type, primary, unique, notNull);
            if (Match(TokenType::TOK_REFERENCES)) {
                Advance(); const auto parent = _current.GetLexeme(); Consume(TokenType::TOK_IDENTIFIER); Consume(TokenType::TOK_LPAREN);
                const auto target = _current.GetLexeme(); Consume(TokenType::TOK_IDENTIFIER); Consume(TokenType::TOK_RPAREN);
                references.emplace_back(columnName, parent, target);
            }
            if (!Match(TokenType::TOK_COMMA)) { break; }
            Advance();
        } while (true);
        Consume(TokenType::TOK_RPAREN);
        Consume(TokenType::TOK_SEMICOLON);
        // Связываем определения внешних ключей с уже разобранными столбцами.
        for (const auto& [column,parent,target] : references) {
            auto it = std::find_if(columns.begin(), columns.end(), [&](const Column& iCol) { return iCol.GetName() == column; });
            if (it == columns.end() || !it->GetReferenceTable().empty()) { throw std::runtime_error("Invalid FOREIGN KEY column"); }
            it->SetReference(parent,target);
        }
        // Для внешнего ключа целевой столбец обязан быть уникальным и иметь тот же тип.
        // Validate the new schema without copying existing rows or indexes.
        for (const auto& column : columns) {
            if (column.GetReferenceTable().empty()) { continue; }
            const Column* pTarget = nullptr;
            if (column.GetReferenceTable() == tableName) {
                for (const auto& target : columns) { if (target.GetName() == column.GetReferenceColumn()) { pTarget = &target; break; } }
            } else if (const auto* pParent = pDb->GetTable(column.GetReferenceTable())) {
                for (int i = 0; i < pParent->GetColumnCount(); ++i) { if (pParent->GetColumnName(i) == column.GetReferenceColumn()) { pTarget = &pParent->GetColumn(i); break; } }
            }
            if (!pTarget || !pTarget->IsUnique() || pTarget->GetType() != column.GetType()) { throw std::runtime_error("FOREIGN KEY: target must be an existing compatible unique column"); }
        }
        if (columns.empty()) { throw std::runtime_error("Table requires at least one column"); }
        if (!pDb->CreateTable(tableName)) { throw std::runtime_error("Table already exists: " + tableName); }
        auto* pNewTable = pDb->GetTable(tableName);
        for (const auto& column : columns) { pNewTable->AddColumn(column); }
    } else {
        throw SyntaxException(SyntaxError::UNKNOWN_CREATE_KEYWORD, _current.GetLine(), _current.GetColumn(), _current.GetLexeme(), "");
    }
}

// DROP удаляет базу, таблицу или индекс после проверки имени объекта.
void Parser::ParseDrop(DatabaseManager& ioManager)
{
    Consume(TokenType::TOK_DROP);

    if (Match(TokenType::TOK_INDEX)) {
        Advance(); const auto name = _current.GetLexeme(); Consume(TokenType::TOK_IDENTIFIER);
        Consume(TokenType::TOK_SEMICOLON); ioManager.GetCurrentDatabase()->DropIndex(name); return;
    }
    if (Match(TokenType::TOK_DATABASE)) {
        Consume(TokenType::TOK_DATABASE);

        std::string dbName = _current.GetLexeme();
        Consume(TokenType::TOK_IDENTIFIER);
        Consume(TokenType::TOK_SEMICOLON);

        ioManager.DropDatabase(dbName);
        return;
    }

    if (Match(TokenType::TOK_TABLE)) {
        Consume(TokenType::TOK_TABLE);

        Database* pDb = ioManager.GetCurrentDatabase();
        if (!pDb) { throw std::runtime_error("No database selected"); }

        std::string tableName = _current.GetLexeme();
        Consume(TokenType::TOK_IDENTIFIER);
        Consume(TokenType::TOK_SEMICOLON);

        pDb->DropTable(tableName);
    } else {
        throw SyntaxException(SyntaxError::UNKNOWN_DROP_KEYWORD, _current.GetLine(), _current.GetColumn(), _current.GetLexeme(), "");
    }
}

// USE выбирает базу, с которой будут работать последующие команды.
void Parser::ParseUse(DatabaseManager& ioManager)
{
    Consume(TokenType::TOK_USE);

    std::string dbName = _current.GetLexeme();
    Consume(TokenType::TOK_IDENTIFIER);
    Consume(TokenType::TOK_SEMICOLON);

    ioManager.UseDatabase(dbName);
}

// По следующему слову определяем, что нужно показать: базы, таблицы или столбцы.
void Parser::ParseShow(DatabaseManager& ioManager)
{
    Consume(TokenType::TOK_SHOW);

    if (Match(TokenType::TOK_TABLES)) {
        ParseShowTables(ioManager);
    } else if (Match(TokenType::TOK_DATABASES)) {
        ParseShowDatabases(ioManager);
    } else if (Match(TokenType::TOK_COLUMNS)) {
        ParseShowColumns(ioManager);
    } else {
        throw SyntaxException(SyntaxError::UNKNOWN_SHOW_KEYWORD, _current.GetLine(), _current.GetColumn(), _current.GetLexeme(), "");
    }
}

// SHOW TABLES выводит имена таблиц выбранной базы.
void Parser::ParseShowTables(DatabaseManager& ioManager)
{
    Consume(TokenType::TOK_TABLES);
    Consume(TokenType::TOK_SEMICOLON);

    Database* pDb = ioManager.GetCurrentDatabase();
    if (!pDb) { throw std::runtime_error("No database selected"); }

    std::vector<std::string> tables = pDb->ListTables();

    for (const auto& name : tables) {
        std::cout << name << "\n";
    }
}

// SHOW DATABASES выводит имена известных менеджеру баз.
void Parser::ParseShowDatabases(DatabaseManager& ioManager)
{
    Consume(TokenType::TOK_DATABASES);
    Consume(TokenType::TOK_SEMICOLON);

    std::vector<std::string> dbs = ioManager.ListDatabases();

    if (dbs.empty()) {
        std::cerr << "There is no database in the disk or memory.\n";
        return;
    }

    for (const auto& name : dbs) {
        std::cout << name << "\n";
    }
}

// SHOW COLUMNS показывает типы, ограничения и индексы столбцов.
void Parser::ParseShowColumns(DatabaseManager& ioManager)
{
    Consume(TokenType::TOK_COLUMNS);
    Consume(TokenType::TOK_FROM);

    Database* pDb = ioManager.GetCurrentDatabase();
    if (!pDb) { throw std::runtime_error("No database selected"); }

    std::string tableName = _current.GetLexeme();
    Consume(TokenType::TOK_IDENTIFIER);
    Consume(TokenType::TOK_SEMICOLON);

    Table* pTable = pDb->GetTable(tableName);
    if (!pTable) {
        throw RuntimeException(RuntimeError::TABLE_NOT_FOUND, _current.GetLine(), _current.GetColumn(), tableName, pDb->GetName());
    }

    std::vector<int> columnIndexes;
    for (int i = 0; i < pTable->GetColumnCount(); i++) {
        columnIndexes.push_back(i);
    }

    std::vector<int> widths = ComputeColumnWidths(pTable, columnIndexes);

    for (std::size_t i = 0; i < columnIndexes.size(); i++) {
        switch (pTable->GetColumnType(columnIndexes[i])) {
            case DataType::INT : widths[i] = std::max(widths[i], 3 /* minimum display width */); break;
            case DataType::DOUBLE : widths[i] = std::max(widths[i], 6 /* minimum display width */); break;
            case DataType::STRING : widths[i] = std::max(widths[i], 6 /* minimum display width */); break;
            case DataType::BOOL : widths[i] = std::max(widths[i], 4 /* minimum display width */); break;
            case DataType::NONE : widths[i] = std::max(widths[i], 4 /* minimum display width */); break;
        }
    }

    PrintBorder(widths, columnIndexes);

    std::cout << "|";
    for (std::size_t i = 0; i < columnIndexes.size(); i++) {
        std::string colName = pTable->GetColumnName(columnIndexes[i]);
        std::cout << " " << colName;

        for (int j = colName.length(); j < widths[i]; j++) {
            std::cout << " ";
        }
        std::cout << " |";
    }

    std::cout << "\n";

    PrintBorder(widths, columnIndexes);

    std::cout << "|";
    for (std::size_t i = 0; i < columnIndexes.size(); i++) {
        int typeLength = 0;

        switch (pTable->GetColumnType(columnIndexes[i])) {
            case DataType::INT : std::cout << " INT";    typeLength = 3; break;
            case DataType::DOUBLE : std::cout << " DOUBLE"; typeLength = 6; break;
            case DataType::STRING : std::cout << " STRING"; typeLength = 6; break;
            case DataType::BOOL : std::cout << " BOOL";   typeLength = 4; break;
            case DataType::NONE : std::cout << " NONE";   typeLength = 4; break;
        }

        for (int j = typeLength; j < widths[i]; j++) {
            std::cout << " ";
        }
        std::cout << " |";
    }
    std::cout << "\n";

    PrintBorder(widths, columnIndexes);
}

// Преобразуем список VALUES в вектор строк и передаём его исполнителю для вставки.
void Parser::ParseInsert(DatabaseManager& ioManager)
{
    Consume(TokenType::TOK_INSERT);
    Consume(TokenType::TOK_INTO);
    Database* pDb = ioManager.GetCurrentDatabase();
    const std::string tableName = _current.GetLexeme();
    Consume(TokenType::TOK_IDENTIFIER);
    Table* pTable = pDb->GetTable(tableName);
    CheckNotNull(pTable, tableName);
    Consume(TokenType::TOK_VALUES);
    InsertQuery query;
    do {
        Consume(TokenType::TOK_LPAREN);
        Row row;
        do {
            row.AddCell(ParseValue());
            if (!Match(TokenType::TOK_COMMA)) { break; }
            Advance();
        } while (true);
        Consume(TokenType::TOK_RPAREN);
        if (pTable->ValidateRow(row) != ValidationResult::OK) { throw std::runtime_error("Invalid row count or type: " + tableName); }
        query.rows.push_back(std::move(row));
        if (!Match(TokenType::TOK_COMMA)) { break; }
        Advance();
    } while (true);
    Consume(TokenType::TOK_SEMICOLON);
    QueryExecutor::Execute(*pTable, query);
}

// ALTER TABLE изменяет схему. Работа с копией позволяет не оставить частично изменённую таблицу при ошибке.
void Parser::ParseAlter(DatabaseManager& ioManager)
{
    Consume(TokenType::TOK_ALTER);
    Consume(TokenType::TOK_TABLE);

    std::string tableName = _current.GetLexeme();
    Consume(TokenType::TOK_IDENTIFIER);

    Database* pDb = ioManager.GetCurrentDatabase();
    if (!pDb) { throw std::runtime_error("No database selected"); }

    Table* pTable = pDb->GetTable(tableName);
    CheckNotNull(pTable, tableName);

    // Редактируем копию таблицы, а не исходный объект.
    Table changed = *pTable;
    Table* pOriginal = pTable;
    pTable = &changed;
    if (Match(TokenType::TOK_ADD)) {
        while (!Match(TokenType::TOK_SEMICOLON)) {
            Consume(TokenType::TOK_ADD);

            if (Match(TokenType::TOK_COLUMN)) {
                Consume(TokenType::TOK_COLUMN);
            } else if (Match(TokenType::TOK_COLUMNS)) {
                Consume(TokenType::TOK_COLUMNS);
            } else {
                throw SyntaxException(SyntaxError::UNEXPECTED_TOKEN, _current.GetLine(), _current.GetColumn(), _current.GetLexeme(), "COLUMN or COLUMNS");
            }

            std::string columnName = _current.GetLexeme();
            Consume(TokenType::TOK_IDENTIFIER);

            DataType type = ParseDataType();
            if (GetColumnIndex(pTable, columnName) >= 0) { throw std::runtime_error("Duplicate column: " + columnName); }
            pTable->AddColumn(Column(columnName, type));

            for (int i = 0; i < static_cast<int>(pTable->GetRowCount()); i++) {
                // Существующие строки получают значение NULL в новом столбце.
                pTable->GetRow(i)->AddCell(Cell());
            }

            if (Match(TokenType::TOK_COMMA)) {
                Consume(TokenType::TOK_COMMA);
                if (Match(TokenType::TOK_SEMICOLON)) { throw std::runtime_error("Trailing comma in ALTER"); }
            } else if (!Match(TokenType::TOK_SEMICOLON)) { throw std::runtime_error("Expected comma or semicolon"); }
        }
    } else if (Match(TokenType::TOK_DROP)) {
        while (!Match(TokenType::TOK_SEMICOLON)) {
            Consume(TokenType::TOK_DROP);

            if (Match(TokenType::TOK_COLUMN)) {
                Consume(TokenType::TOK_COLUMN);
            } else if (Match(TokenType::TOK_COLUMNS)) {
                Consume(TokenType::TOK_COLUMNS);
            } else {
                throw SyntaxException(SyntaxError::UNEXPECTED_TOKEN, _current.GetLine(), _current.GetColumn(), _current.GetLexeme(), "COLUMN or COLUMNS");
            }

            std::string columnName = _current.GetLexeme();
            Consume(TokenType::TOK_IDENTIFIER);

            int columnIndex = GetColumnIndex(pTable, columnName);
            if (columnIndex == -1) {
                throw RuntimeException(RuntimeError::COLUMN_NOT_FOUND, _current.GetLine(), _current.GetColumn(), columnName, pTable->GetName());
            }

            for (int i = 0; i < static_cast<int>(pTable->GetRowCount()); i++) {
                pTable->GetRow(i)->DropCell(columnIndex);
            }

            if (pTable->GetColumnCount() == 1) { throw std::runtime_error("Cannot drop last column"); }
            pTable->DropColumn(columnIndex);

            if (Match(TokenType::TOK_COMMA)) {
                Consume(TokenType::TOK_COMMA);
                if (Match(TokenType::TOK_SEMICOLON)) { throw std::runtime_error("Trailing comma in ALTER"); }
            } else if (!Match(TokenType::TOK_SEMICOLON)) { throw std::runtime_error("Expected comma or semicolon"); }
        }
    } else {
        throw SyntaxException(SyntaxError::UNEXPECTED_TOKEN, _current.GetLine(), _current.GetColumn(), _current.GetLexeme(), "ADD or DROP");
    }

    Consume(TokenType::TOK_SEMICOLON);
    changed.ValidateConstraints();
    *pOriginal = std::move(changed);
}

// Один элемент SELECT: имя столбца или агрегатная функция с необязательным псевдонимом.
Projection Parser::ParseProjection()
{
    Projection projection;
    if (Match(TokenType::TOK_COUNT) || Match(TokenType::TOK_AVG) || Match(TokenType::TOK_SUM) || Match(TokenType::TOK_MIN) || Match(TokenType::TOK_MAX)) {
        projection.aggregate = _current.GetType(); Advance(); Consume(TokenType::TOK_LPAREN);
        projection.column = _current.GetLexeme(); Consume(Match(TokenType::TOK_STAR) ? TokenType::TOK_STAR : TokenType::TOK_IDENTIFIER);
        Consume(TokenType::TOK_RPAREN);
    } else { projection.column = _current.GetLexeme(); Consume(TokenType::TOK_IDENTIFIER); }
    return projection;
}
// Разбираем SELECT по порядку SQL-клауз и формируем SelectQuery. Исполнение выполняется отдельным классом.
void Parser::ParseSelect(DatabaseManager& ioManager)
{
    Consume(TokenType::TOK_SELECT);
    SelectQuery query;
    query.distinct = Match(TokenType::TOK_DISTINCT);
    if (query.distinct) { Advance(); }
    query.selectAll = Match(TokenType::TOK_STAR);
    if (query.selectAll) { Advance(); }
    else {
        while (true) {
            auto projection = ParseProjection();
            query.grouped |= projection.aggregate != TokenType::TOK_IDENTIFIER;
            if (Match(TokenType::TOK_AS)) { Advance(); projection.alias = _current.GetLexeme(); Consume(TokenType::TOK_IDENTIFIER); }
            query.projections.push_back(std::move(projection));
            if (!Match(TokenType::TOK_COMMA)) { break; }
            Advance();
        }
    }
    Consume(TokenType::TOK_FROM);
    Database* pDb = ioManager.GetCurrentDatabase();
    const auto tableName = _current.GetLexeme(); Consume(TokenType::TOK_IDENTIFIER);
    const Table* pTable = pDb->GetTable(tableName); CheckNotNull(pTable, tableName);
    std::optional<Table> joined;
    if (Match(TokenType::TOK_JOIN) || Match(TokenType::TOK_INNER) || Match(TokenType::TOK_LEFT) || Match(TokenType::TOK_RIGHT) || Match(TokenType::TOK_FULL)) {
        joined = ParseJoin(pDb, pTable); pTable = &*joined;
    }
    if (Match(TokenType::TOK_WHERE)) { Advance(); query.pWhere = ParseExpression(pTable); }
    if (Match(TokenType::TOK_GROUP)) {
        query.grouped = true; Advance(); Consume(TokenType::TOK_BY);
        while (true) {
            query.groupColumns.push_back(_current.GetLexeme()); Consume(TokenType::TOK_IDENTIFIER);
            if (!Match(TokenType::TOK_COMMA)) { break; }
            Advance();
        }
    }
    if (Match(TokenType::TOK_HAVING)) {
        query.grouped = true; Advance(); auto projection = ParseProjection(); const auto op = _current.GetType();
        if (!CheckOperator(op)) { throw std::runtime_error("Expected HAVING comparison"); }
        Advance(); query.having = GroupFilter{std::move(projection), op, ParseValue()};
    }
    if (Match(TokenType::TOK_ORDER)) {
        Advance(); Consume(TokenType::TOK_BY); query.orderColumn = _current.GetLexeme(); Consume(TokenType::TOK_IDENTIFIER);
        query.descending = Match(TokenType::TOK_DESC);
        if (query.descending || Match(TokenType::TOK_ASC)) { Advance(); }
    }
    if (Match(TokenType::TOK_LIMIT)) { query.limit = ParseLimitValue(); }
    Consume(TokenType::TOK_SEMICOLON);
    QueryExecutor::Execute(*pTable, query);
}

// Разбираем соединение двух таблиц по равенству столбцов и создаём временную объединённую таблицу.
Table Parser::ParseJoin(Database* ipDb, const Table* ipTable1)
{
    const TokenType joinType = _current.GetType();
    if (!Match(TokenType::TOK_JOIN)) { Advance(); }
    if (Match(TokenType::TOK_OUTER)) { Advance(); }
    Consume(TokenType::TOK_JOIN);
    const std::string table2Name = _current.GetLexeme();
    Consume(TokenType::TOK_IDENTIFIER);
    Table* pTable2 = ipDb->GetTable(table2Name);
    CheckNotNull(pTable2, table2Name);
    Consume(TokenType::TOK_ON);
    const std::string leftName = _current.GetLexeme();
    Consume(TokenType::TOK_IDENTIFIER);
    Consume(TokenType::TOK_DOT);
    const std::string leftColumn = _current.GetLexeme();
    Consume(TokenType::TOK_IDENTIFIER);
    Consume(TokenType::TOK_EQUAL);
    const std::string rightName = _current.GetLexeme();
    Consume(TokenType::TOK_IDENTIFIER);
    Consume(TokenType::TOK_DOT);
    const std::string rightColumn = _current.GetLexeme();
    Consume(TokenType::TOK_IDENTIFIER);
    const int leftIndex = GetColumnIndex(ipTable1, leftColumn);
    const int rightIndex = GetColumnIndex(pTable2, rightColumn);
    if (leftName != ipTable1->GetName() || rightName != table2Name || leftIndex < 0 || rightIndex < 0) { throw std::runtime_error("Invalid JOIN columns"); }
    return QueryExecutor::Join(*ipTable1, *pTable2, leftIndex, rightIndex, joinType);
}

// Собираем присваивания SET, необязательный WHERE и LIMIT; передаём UpdateQuery исполнителю.
void Parser::ParseUpdate(DatabaseManager& ioManager)
{
    Consume(TokenType::TOK_UPDATE);
    Database* pDb = ioManager.GetCurrentDatabase();
    const std::string tableName = _current.GetLexeme();
    Consume(TokenType::TOK_IDENTIFIER);
    Table* pTable = pDb->GetTable(tableName);
    CheckNotNull(pTable, tableName);
    Consume(TokenType::TOK_SET);
    UpdateQuery query;
    do {
        const std::string column = _current.GetLexeme();
        Consume(TokenType::TOK_IDENTIFIER);
        const int index = GetColumnIndex(pTable, column);
        if (index < 0) { throw std::runtime_error("Unknown update column: " + column); }
        Consume(TokenType::TOK_EQUAL);
        Cell value = ParseValue();
        if (!value.IsNull() && value.GetType() != pTable->GetColumnType(index)) { throw std::runtime_error("Update type mismatch"); }
        query.changes.emplace_back(index, std::move(value));
        if (!Match(TokenType::TOK_COMMA)) { break; }
        Advance();
    } while (true);
    if (Match(TokenType::TOK_WHERE)) { Advance(); query.pWhere = ParseExpression(pTable); }
    if (Match(TokenType::TOK_LIMIT)) { query.limit = ParseLimitValue(); }
    Consume(TokenType::TOK_SEMICOLON);
    QueryExecutor::Execute(*pTable, query);
}

// Разбираем условие удаления и ограничение числа строк, формируем DeleteQuery.
void Parser::ParseDelete(DatabaseManager& ioManager)
{
    Consume(TokenType::TOK_DELETE);
    Consume(TokenType::TOK_FROM);
    Database* pDb = ioManager.GetCurrentDatabase();
    const std::string tableName = _current.GetLexeme();
    Consume(TokenType::TOK_IDENTIFIER);
    Table* pTable = pDb->GetTable(tableName);
    CheckNotNull(pTable, tableName);
    DeleteQuery query;
    if (Match(TokenType::TOK_WHERE)) { Advance(); query.pWhere = ParseExpression(pTable); }
    if (Match(TokenType::TOK_LIMIT)) { query.limit = ParseLimitValue(); }
    Consume(TokenType::TOK_SEMICOLON);
    QueryExecutor::Execute(*pTable, query);
}

// Удаляем все строки таблицы, сохраняя столбцы и ограничения.
void Parser::ParseTruncate(DatabaseManager& ioManager)
{
    Consume(TokenType::TOK_TRUNCATE);

    Consume(TokenType::TOK_TABLE);

    std::string tableName = _current.GetLexeme();

    Consume(TokenType::TOK_IDENTIFIER);

    Database* pDb = ioManager.GetCurrentDatabase();
    if (!pDb) { throw std::runtime_error("No database selected"); }

    Table* pTable = pDb->GetTable(tableName);
    CheckNotNull(pTable, tableName);

    Consume(TokenType::TOK_SEMICOLON);
    pTable->ClearRows();

}

// Обрабатываем переименование столбца и проверяем отсутствие конфликтов имён.
void Parser::ParseRename(DatabaseManager& ioManager)
{
    Consume(TokenType::TOK_RENAME);

    if (Match(TokenType::TOK_TABLE)) {
        Consume(TokenType::TOK_TABLE);

        std::string currentTableName = _current.GetLexeme();
        Consume(TokenType::TOK_IDENTIFIER);

        Consume(TokenType::TOK_TO);

        std::string newTableName = _current.GetLexeme();
        Consume(TokenType::TOK_IDENTIFIER);
        Consume(TokenType::TOK_SEMICOLON);

        Database* pDb = ioManager.GetCurrentDatabase();
        if (!pDb) { throw std::runtime_error("No database selected"); }

        Table* pTable = pDb->GetTable(currentTableName);
        if (!pTable) {
            throw std::runtime_error("Table not found");
        }

        std::string base = "./databases/" + pDb->GetName();

        std::string oldStruct = base + "/tables/" + currentTableName + ".tbl";
        std::string oldData   = base + "/data/"   + currentTableName + ".dat";

        std::string newStruct = base + "/tables/" + newTableName + ".tbl";
        std::string newData   = base + "/data/"   + newTableName + ".dat";

        if (currentTableName == newTableName) { return; }
        if (pDb->GetTable(newTableName) || (!std::filesystem::exists(base + "/database.sdb") && (std::filesystem::exists(newStruct) || std::filesystem::exists(newData)))) { throw std::runtime_error("Table already exists: " + newTableName); }
        pTable->SetName(newTableName);
        pTable->SetStructurePath(newStruct);
        pTable->SetDataPath(newData);
        pDb->SaveDatabase();
        std::filesystem::remove(oldStruct);
        std::filesystem::remove(oldData);

        std::cout << "Table renamed successfully\n";
    } else if (Match(TokenType::TOK_COLUMN)) {
        Consume(TokenType::TOK_COLUMN);

        std::string currentColumnName = _current.GetLexeme();
        Consume(TokenType::TOK_IDENTIFIER);

        Consume(TokenType::TOK_TO);

        std::string newColumnName = _current.GetLexeme();
        Consume(TokenType::TOK_IDENTIFIER);

        Consume(TokenType::TOK_FROM);

        std::string tableName = _current.GetLexeme();
        Consume(TokenType::TOK_IDENTIFIER);

        Database* pDb = ioManager.GetCurrentDatabase();
        if (!pDb) { throw std::runtime_error("No database selected"); }

        Table* pTable = pDb->GetTable(tableName);
        if (!pTable) {
            throw std::runtime_error("Table not found");
        }

        int columnIndex = GetColumnIndex(pTable, currentColumnName);
        if (columnIndex == -1) {
            throw std::runtime_error("Column not found");
        }

        for (int i = 0; i < pTable->GetColumnCount(); i++) {
            if (pTable->GetColumnName(i) == newColumnName) {
                throw std::runtime_error("Column already exists");
            }
        }

        Consume(TokenType::TOK_SEMICOLON);
        pTable->GetColumn(columnIndex).SetName(newColumnName);

    } else {
        throw std::runtime_error("RENAME requires TABLE or COLUMN");
    }
}
