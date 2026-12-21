// Вспомогательные алгоритмы: сравнение значений, выбор строк, LIKE, поиск имён столбцов и табличный вывод.
#include "helper.h"
#include "error.h"

#include <algorithm>
#include <iostream>
#include <set>
#include <numeric>
#include <stdexcept>

// Преобразует тип токена в текст для сообщений о синтаксической ошибке.
std::string ConvertTokenTypeToString(const TokenType iType)
{
    switch (iType) {
        case TokenType::TOK_CREATE        : return "CREATE";
        case TokenType::TOK_DROP          : return "DROP";
        case TokenType::TOK_SHOW          : return "SHOW";
        case TokenType::TOK_SAVE          : return "SAVE";
        case TokenType::TOK_LOAD          : return "LOAD";
        case TokenType::TOK_TABLE         : return "TABLE";
        case TokenType::TOK_TABLES        : return "TABLES";
        case TokenType::TOK_COLUMN        : return "COLUMN";
        case TokenType::TOK_COLUMNS       : return "COLUMNS";
        case TokenType::TOK_DATABASE      : return "DATABASE";
        case TokenType::TOK_DATABASES     : return "DATABASES";
        case TokenType::TOK_USE           : return "USE";
        case TokenType::TOK_INSERT        : return "INSERT";
        case TokenType::TOK_INTO          : return "INTO";
        case TokenType::TOK_VALUES        : return "VALUES";
        case TokenType::TOK_SELECT        : return "SELECT";
        case TokenType::TOK_FROM          : return "FROM";
        case TokenType::TOK_DELETE        : return "DELETE";
        case TokenType::TOK_UPDATE        : return "UPDATE";
        case TokenType::TOK_SET           : return "SET";
        case TokenType::TOK_WHERE         : return "WHERE";
        case TokenType::TOK_LIMIT         : return "LIMIT";
        case TokenType::TOK_LIKE          : return "LIKE";
        case TokenType::TOK_ORDER         : return "ORDER";
        case TokenType::TOK_BY            : return "BY";
        case TokenType::TOK_ASC           : return "ASC";
        case TokenType::TOK_DESC          : return "DESC";
        case TokenType::TOK_INT           : return "INT";
        case TokenType::TOK_DOUBLE        : return "DOUBLE";
        case TokenType::TOK_STRING_TYPE   : return "STRING";
        case TokenType::TOK_BOOL          : return "BOOL";
        case TokenType::TOK_AND           : return "AND";
        case TokenType::TOK_OR            : return "OR";
        case TokenType::TOK_PRIMARY : return "PRIMARY";
        case TokenType::TOK_KEY : return "KEY";
        case TokenType::TOK_UNIQUE : return "UNIQUE";
        case TokenType::TOK_NOT           : return "NOT";
        case TokenType::TOK_TRUE          : return "TRUE";
        case TokenType::TOK_FALSE         : return "FALSE";
        case TokenType::TOK_NULL          : return "NULL";
        case TokenType::TOK_EQUAL         : return "'='";
        case TokenType::TOK_EQUAL_EQUAL   : return "'=='";
        case TokenType::TOK_NOT_EQUAL     : return "'!='";
        case TokenType::TOK_GREATER       : return "'>'";
        case TokenType::TOK_GREATER_EQUAL : return "'>='";
        case TokenType::TOK_LESS          : return "'<'";
        case TokenType::TOK_LESS_EQUAL    : return "'<='";
        case TokenType::TOK_LPAREN        : return "'('";
        case TokenType::TOK_RPAREN        : return "')'";
        case TokenType::TOK_COMMA         : return "','";
        case TokenType::TOK_STAR          : return "'*'";
        case TokenType::TOK_SEMICOLON     : return "';'";
        case TokenType::TOK_NUMBER        : return "NUMBER";
        case TokenType::TOK_STRING        : return "STRING";
        case TokenType::TOK_IDENTIFIER    : return "IDENTIFIER";
        case TokenType::TOK_END_OF_FILE   : return "END OF FILE";
        default                           : return "UNKNOWN";
    }
}

// Печатает горизонтальную границу ASCII-таблицы с учётом ширины столбцов.
void PrintBorder(const std::vector<int>& iWidths, const std::vector<int>& iColumnIndexes)
{
    for (std::size_t i = 0; i < iColumnIndexes.size(); i++) {
        std::cout << '+' << std::string(iWidths[i] + 2 /* padding */, '-');
    }
    std::cout << "+\n";
}

// Сравнивает две ячейки в соответствии с оператором WHERE или HAVING.
bool EvaluateCondition(const Cell& iLeft, const TokenType iOp, const Cell& iRight)
{
    if (iOp == TokenType::TOK_IS) { return iLeft.IsNull(); }
    if (iOp == TokenType::TOK_NOT) { return !iLeft.IsNull(); }
    // Обычное сравнение с NULL не проходит фильтр. IS NULL и IS NOT NULL обработаны выше.
    if (iLeft.IsNull() || iRight.IsNull()) { return false; }
    if (iOp == TokenType::TOK_LIKE) {
        return iLeft.IsString() && iRight.IsString() && MatchLike(iLeft.GetString(), iRight.GetString());
    }
    // INT и DOUBLE приводятся к double при сравнении разных числовых типов; прочие несовпадения запрещены.
    if (iLeft.GetType() != iRight.GetType()) {
        if ((iLeft.IsInt() || iLeft.IsDouble()) && (iRight.IsInt() || iRight.IsDouble())) {
            return EvaluateCondition(Cell(iLeft.IsInt() ? static_cast<double>(iLeft.GetInt()) : iLeft.GetDouble()), iOp, Cell(iRight.IsInt() ? static_cast<double>(iRight.GetInt()) : iRight.GetDouble()));
        }
        throw std::runtime_error("Incompatible comparison types");
    }
    switch (iOp) {
        case TokenType::TOK_EQUAL:
        case TokenType::TOK_EQUAL_EQUAL : return iLeft == iRight;
        case TokenType::TOK_NOT_EQUAL : return iLeft != iRight;
        case TokenType::TOK_GREATER : return iLeft > iRight;
        case TokenType::TOK_LESS : return iLeft < iRight;
        case TokenType::TOK_GREATER_EQUAL : return iLeft >= iRight;
        case TokenType::TOK_LESS_EQUAL : return iLeft <= iRight;
        default : return false;
    }
}

// Подбирает номера строк: пытается использовать индекс, иначе проверяет всю таблицу.
std::vector<int> GetMatchingRows(const Table* ipTable, const int iColIndex, const TokenType iOp, const Cell& iCompVal)
{
    if (iOp == TokenType::TOK_EQUAL || iOp == TokenType::TOK_EQUAL_EQUAL) {
        if (auto rows = ipTable->FindIndexedRows(iColIndex, iCompVal)) { return std::move(*rows); }
    }
    if (iOp == TokenType::TOK_GREATER || iOp == TokenType::TOK_GREATER_EQUAL || iOp == TokenType::TOK_LESS || iOp == TokenType::TOK_LESS_EQUAL) {
        if (auto rows = ipTable->FindRange(iColIndex, iCompVal, iOp == TokenType::TOK_GREATER || iOp == TokenType::TOK_GREATER_EQUAL, iOp == TokenType::TOK_GREATER_EQUAL || iOp == TokenType::TOK_LESS_EQUAL)) { return std::move(*rows); }
    }
    // Full Scan: без подходящего индекса сравниваем каждую строку, сложность O(n).
    std::vector<int> matchingRows;

    for (int i = 0; i < ipTable->GetRowCount(); i++) {
        const Cell& val = ipTable->SelectAll()[i].GetCell(iColIndex);

        if (EvaluateCondition(val, iOp, iCompVal)) {
            matchingRows.push_back(i);
        }
    }

    return matchingRows;
}

// Линейно ищет столбец по имени. -1 означает отсутствие; повтор имени — неоднозначность после JOIN.
int GetColumnIndex(const Table* ipTable, const std::string& iColumnName)
{
    int found = -1;
    for (int i = 0; i < ipTable->GetColumnCount(); ++i) {
        if (ipTable->GetColumnName(i) == iColumnName) {
            if (found >= 0) {
                throw std::runtime_error("Ambiguous column: " + iColumnName);
            }
            found = i;
        }
    }
    return found;
}

// Проверяет полученный указатель на таблицу перед обращением к её данным.
void CheckNotNull(const void* ipTable, const std::string& iTableName)
{
    if (!ipTable) {
        throw RuntimeException(RuntimeError::TABLE_NOT_FOUND, 0, 0, iTableName, "");
    }
}

// Проверяет, входит ли токен в набор поддерживаемых операторов сравнения.
bool CheckOperator(const TokenType iOperatorType)
{
    switch (iOperatorType) {
        case TokenType::TOK_EQUAL: case TokenType::TOK_EQUAL_EQUAL:
        case TokenType::TOK_NOT_EQUAL: case TokenType::TOK_GREATER:
        case TokenType::TOK_GREATER_EQUAL: case TokenType::TOK_LESS:
        case TokenType::TOK_LESS_EQUAL: case TokenType::TOK_LIKE: return true;
        default: return false;
    }
}

// Создаёт вектор номеров строк от 0 до n-1 (запрос без WHERE).
std::vector<int> GetAllRowIndexes(const Table* ipTable)
{
    std::vector<int> indexes(ipTable->GetRowCount());
    std::iota(indexes.begin(), indexes.end(), 0);
    return indexes;
}

// Сопоставляет строку с шаблоном SQL LIKE: % — любое число байтов, _ — один байт.
bool MatchLike(const std::string& iText, const std::string& iPattern)
{
    // Храним позицию последнего % и позицию для повторной попытки, чтобы обходиться без рекурсии.
    std::size_t textIndex = 0, patternIndex = 0, starIndex = std::string::npos, retryIndex = 0;
    while (textIndex < iText.size()) {
        if (patternIndex < iPattern.size() && iPattern[patternIndex] == '%') {
            starIndex = patternIndex++;
            retryIndex = textIndex;
        } else if (patternIndex < iPattern.size() && (iPattern[patternIndex] == '_' || iPattern[patternIndex] == iText[textIndex])) {
            ++patternIndex;
            ++textIndex;
        // Если символы не совпали, расширяем участок, соответствующий последнему %, на один байт.
        } else if (starIndex != std::string::npos) {
            patternIndex = starIndex + 1;
            textIndex = ++retryIndex;
        } else {
            return false;
        }
    }
    while (patternIndex < iPattern.size() && iPattern[patternIndex] == '%') { ++patternIndex; }
    return patternIndex == iPattern.size();
}

// Начальная ширина для вывода определяется длиной имени столбца или псевдонима AS.
std::vector<int> ComputeColumnWidths(const Table* ipTable, const std::vector<int>& iColIndexes, const std::vector<std::string>& iAliasNames)
{
    std::vector<int> widths;

    for (std::size_t i = 0; i < iColIndexes.size(); i++) {
        std::string headerName = (i < iAliasNames.size() && !iAliasNames[i].empty()) ? iAliasNames[i] : ipTable->GetColumnName(iColIndexes[i]);

        widths.push_back(headerName.length());
    }

    return widths;
}

// DISTINCT: множество векторов выбранных ячеек хранит уже встречавшиеся комбинации.
void RemoveDuplicateRows(const Table* ipTable, const std::vector<int>& iColumnIndexes, std::vector<int>& ioRowIndexes)
{
    const auto& rows = ipTable->SelectAll();
    std::set<std::vector<Cell>> seen;
    // remove_if отмечает повторы, erase удаляет их из списка номеров; сами строки таблицы не изменяются.
    ioRowIndexes.erase(std::remove_if(ioRowIndexes.begin(), ioRowIndexes.end(), [&](const int iRowIndex) {
        std::vector<Cell> values;
        values.reserve(iColumnIndexes.size());
        for (const int index : iColumnIndexes) { values.push_back(rows.at(iRowIndex).GetCell(index)); }
        return !seen.insert(std::move(values)).second;
    }), ioRowIndexes.end());
}

// Вывод результата в консоль: сначала измеряем максимальные ширины, затем заголовки и значения.
void PrintTableResult(const Table* ipTable, const std::vector<int>& iColIndexes, const std::vector<int>& iRowIndexes, const std::vector<std::string>& iAliasNames, const bool iDistinct)
{
    std::vector<int> widths = ComputeColumnWidths(ipTable, iColIndexes, iAliasNames);

    auto order = iRowIndexes;
    if (iDistinct) { RemoveDuplicateRows(ipTable, iColIndexes, order); }
    // Используем ссылки на исходные строки вместо их копирования; расширяем колонки по данным результата.
    const auto& allRows = ipTable->SelectAll();
    for (const int rowIndex : order) {
        for (std::size_t i = 0; i < iColIndexes.size(); ++i) {
            widths[i] = std::max(widths[i], static_cast<int>(allRows.at(rowIndex).GetCell(iColIndexes[i]).ToString().size()));
        }
    }
    PrintBorder(widths, iColIndexes);

    std::cout << "|";
    for (std::size_t i = 0; i < iColIndexes.size(); i++) {
        std::string colName = (i < iAliasNames.size() && !iAliasNames[i].empty()) ? iAliasNames[i] : ipTable->GetColumnName(iColIndexes[i]);
        std::cout << ' ' << colName << std::string(widths[i] - colName.size(), ' ') << " |";
    }

    std::cout << "\n";

    PrintBorder(widths, iColIndexes);

    for (const int r : order) {
        const Row& row = allRows.at(r);

        std::cout << "|";

        for (std::size_t i = 0; i < iColIndexes.size(); i++) {
            std::string val = row.GetCell(iColIndexes[i]).ToString();
            std::cout << ' ' << val << std::string(widths[i] - val.size(), ' ') << " |";
        }

        std::cout << "\n";
    }

    PrintBorder(widths, iColIndexes);
}

