// Исполнитель запросов. Выполняет фильтрацию, JOIN, GROUP BY, HAVING, ORDER BY, DISTINCT, LIMIT и операции над строками.
#include "queryExecutor.h"
#include "helper.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <stdexcept>

namespace {
// Получаем номер столбца по имени, а при неизвестном имени сообщаем об ошибке.
int ResolveColumn(const Table& iTable, const std::string& iName)
{
    const int column = GetColumnIndex(&iTable, iName);
    if (column < 0) { throw std::runtime_error("Unknown column: " + iName); }
    return column;
}
// Определяем тип результата агрегатной функции или обычного столбца.
DataType ResolveType(const Table& iTable, const Projection& iProjection)
{
    const auto op = iProjection.aggregate;
    if (iProjection.column == "*") {
        if (op != TokenType::TOK_COUNT) { throw std::runtime_error("Only COUNT accepts *"); }
        return DataType::INT;
    }
    const auto type = iTable.GetColumnType(ResolveColumn(iTable, iProjection.column));
    if (op == TokenType::TOK_COUNT) { return DataType::INT; }
    if (op == TokenType::TOK_SUM || op == TokenType::TOK_AVG) {
        if (type != DataType::INT && type != DataType::DOUBLE) { throw std::runtime_error("SUM and AVG require numeric columns"); }
        return DataType::DOUBLE;
    }
    return type;
}
// Вычисляем агрегат по номерам строк группы. COUNT(*) считает строки, остальные агрегаты пропускают NULL.
Cell Aggregate(const Table& iTable, const std::vector<int>& iRows, const Projection& iProjection)
{
    const auto op = iProjection.aggregate;
    const int column = iProjection.column == "*" ? -1 : ResolveColumn(iTable, iProjection.column);
    const auto& rows = iTable.SelectAll();
    if (op == TokenType::TOK_IDENTIFIER) { return rows.at(iRows.front()).GetCell(column); }
    std::size_t count = 0;
    long double sum = 0;
    Cell extreme;
    for (const int row : iRows) {
        if (column < 0) { ++count; continue; }
        const auto& cell = rows[row].GetCell(column);
        if (cell.IsNull()) { continue; }
        ++count;
        if (op == TokenType::TOK_SUM || op == TokenType::TOK_AVG) { sum += cell.IsInt() ? static_cast<long double>(cell.GetInt()) : cell.GetDouble(); }
        else if (op == TokenType::TOK_MIN || op == TokenType::TOK_MAX) {
            if (count == 1 || (op == TokenType::TOK_MIN ? cell < extreme : extreme < cell)) { extreme = cell; }
        }
    }
    if (op == TokenType::TOK_COUNT) {
        if (count > static_cast<std::size_t>(std::numeric_limits<int>::max())) { throw std::runtime_error("COUNT overflow"); }
        return Cell(static_cast<int>(count));
    }
    if (!count) { return Cell(); }
    if (op == TokenType::TOK_SUM || op == TokenType::TOK_AVG) {
        const double value = static_cast<double>(op == TokenType::TOK_SUM ? sum : sum / count);
        if (!std::isfinite(value)) { throw std::runtime_error("Aggregate numeric overflow"); }
        return Cell(value);
    }
    return extreme;
}
}

// Вычисляем дерево WHERE рекурсивно. AND и OR используют сокращённое вычисление C++.
bool QueryExecutor::Evaluate(const Row& iRow, const Expression& iExpression)
{
    if (iExpression.op == TokenType::TOK_AND) { return Evaluate(iRow, *iExpression.pLeft) && Evaluate(iRow, *iExpression.pRight); }
    if (iExpression.op == TokenType::TOK_OR) { return Evaluate(iRow, *iExpression.pLeft) || Evaluate(iRow, *iExpression.pRight); }
    return EvaluateCondition(iRow.GetCell(iExpression.column), iExpression.op, iExpression.value);
}
// Для простого сравнения пытаемся использовать индекс; если подходящего нет, перебираем строки.
std::vector<int> QueryExecutor::Filter(const Table& iTable, const Expression& iExpression)
{
    if (!iExpression.pLeft) { return GetMatchingRows(&iTable, iExpression.column, iExpression.op, iExpression.value); }
    std::vector<int> result;
    const auto& rows = iTable.SelectAll();
    for (int i = 0; i < iTable.GetRowCount(); ++i) { if (Evaluate(rows[i], iExpression)) { result.push_back(i); } }
    return result;
}
// Формируем заголовок результирующего столбца: AS, имя столбца или название агрегата.
std::string QueryExecutor::GetLabel(const Projection& iProjection)
{
    if (!iProjection.alias.empty()) { return iProjection.alias; }
    const auto op = iProjection.aggregate;
    if (op == TokenType::TOK_IDENTIFIER) { return iProjection.column; }
    std::string function;
    switch (op) {
        case TokenType::TOK_COUNT: function = "COUNT"; break;
        case TokenType::TOK_SUM: function = "SUM"; break;
        case TokenType::TOK_AVG: function = "AVG"; break;
        case TokenType::TOK_MIN: function = "MIN"; break;
        case TokenType::TOK_MAX: function = "MAX"; break;
        default: throw std::runtime_error("Unknown aggregation");
    }
    return function + "(" + iProjection.column + ")";
}
// GROUP BY распределяет строки по ключам группировки, вычисляет агрегаты и применяет HAVING.
Table QueryExecutor::Group(const Table& iTable, const std::vector<int>& iRows, const std::vector<std::string>& iGroupColumns, const std::vector<Projection>& iProjections, const std::optional<GroupFilter>& iHaving)
{
    Table result("GROUP_RESULT");
    std::vector<int> groupColumns;
    for (const auto& name : iGroupColumns) { groupColumns.push_back(ResolveColumn(iTable, name)); }
    const auto validate = [&](const Projection& iProjection) {
        if (iProjection.aggregate == TokenType::TOK_IDENTIFIER && std::find(iGroupColumns.begin(), iGroupColumns.end(), iProjection.column) == iGroupColumns.end()) { throw std::runtime_error("Non-aggregated column must appear in GROUP BY"); }
        return ResolveType(iTable, iProjection);
    };
    for (const auto& projection : iProjections) { result.AddColumn(Column(GetLabel(projection), validate(projection))); }
    if (iHaving) {
        const auto type = validate(iHaving->projection);
        const auto& value = iHaving->value;
        if (iHaving->op == TokenType::TOK_LIKE && (type != DataType::STRING || !value.IsString())) { throw std::runtime_error("LIKE requires strings"); }
        if (!value.IsNull() && type != value.GetType() && !((type == DataType::INT || type == DataType::DOUBLE) && (value.IsInt() || value.IsDouble()))) { throw std::runtime_error("Incompatible HAVING comparison types"); }
    }
    // Ключ карты — вектор значений столбцов группировки; значение — номера строк соответствующей группы.
    std::map<std::vector<Cell>, std::vector<int>> groups;
    // Агрегат без GROUP BY создаёт одну общую группу, даже если исходный выбор пуст.
    if (groupColumns.empty()) { groups[{}] = iRows; }
    else {
        const auto& rows = iTable.SelectAll();
        for (const int index : iRows) {
            std::vector<Cell> key;
            for (const int col : groupColumns) { key.push_back(rows[index].GetCell(col)); }
            groups[std::move(key)].push_back(index);
        }
    }
    // Для каждой группы вычисляем HAVING и формируем одну строку результата.
    for (const auto& [key, indexes] : groups) {
        if (iHaving && !EvaluateCondition(Aggregate(iTable, indexes, iHaving->projection), iHaving->op, iHaving->value)) { continue; }
        Row row;
        for (const auto& projection : iProjections) { row.AddCell(Aggregate(iTable, indexes, projection)); }
        if (result.InsertRow(row) != ValidationResult::OK) { throw std::runtime_error("Invalid aggregation result"); }
    }
    return result;
}
// Выбираем текстовое описание способа доступа к данным: полный просмотр или использование индекса.
std::string QueryExecutor::Explain(const Table& iTable, const Expression* ipExpression)
{
    if (!ipExpression || ipExpression->pLeft) { return "Full Scan"; }
    const auto& col = iTable.GetColumn(ipExpression->column);
    if (ipExpression->value.IsNull() || ipExpression->value.GetType() != col.GetType()) { return "Full Scan"; }
    const auto op = ipExpression->op;
    if ((op == TokenType::TOK_EQUAL || op == TokenType::TOK_EQUAL_EQUAL) && col.IsUnique()) { return "Hash Index Scan: " + col.GetName(); }
    if (!col.GetIndexName().empty() && (op == TokenType::TOK_EQUAL || op == TokenType::TOK_EQUAL_EQUAL || op == TokenType::TOK_GREATER || op == TokenType::TOK_GREATER_EQUAL || op == TokenType::TOK_LESS || op == TokenType::TOK_LESS_EQUAL)) { return "B+ Tree Index Scan: " + col.GetIndexName(); }
    return "Full Scan";
}

// Хешируем ключи правой таблицы и ищем совпадающие строки для левой; внешнее соединение добавляет NULL при отсутствии пары.
Table QueryExecutor::Join(const Table& iLeft, const Table& iRight, const int iLeftIndex, const int iRightIndex, const TokenType iType)
{
    const auto leftType = iLeft.GetColumnType(iLeftIndex);
    const auto rightType = iRight.GetColumnType(iRightIndex);
    if (leftType != rightType) { throw std::runtime_error("JOIN requires matching column types"); }
    const auto& leftRows = iLeft.SelectAll();
    const auto& rightRows = iRight.SelectAll();
    Table result("result");
    for (int i = 0; i < iLeft.GetColumnCount(); ++i) { result.AddColumn(Column(iLeft.GetColumnName(i), iLeft.GetColumnType(i))); }
    for (int i = 0; i < iRight.GetColumnCount(); ++i) { result.AddColumn(Column(iRight.GetColumnName(i), iRight.GetColumnType(i))); }
    const auto key = [](const Cell& iCell) { return iCell.IsDouble() && iCell.GetDouble() == 0.0 ? std::string("0") : iCell.ToString(); };
    // Хеш-таблица правой стороны хранит все номера строк для каждого значения ключа.
    std::unordered_map<std::string, std::vector<std::size_t>> index;
    index.reserve(rightRows.size());
    for (std::size_t i = 0; i < rightRows.size(); ++i) {
        const auto& cell = rightRows[i].GetCell(iRightIndex);
        if (!cell.IsNull()) { index[key(cell)].push_back(i); }
    }
    // В результирующую строку копируем ячейки обеих таблиц; недостающую сторону заполняем NULL.
    const auto append = [&](const Row* ipLeft, const Row* ipRight) {
        Row row;
        for (int i = 0; i < iLeft.GetColumnCount(); ++i) { row.AddCell(ipLeft ? ipLeft->GetCell(i) : Cell()); }
        for (int i = 0; i < iRight.GetColumnCount(); ++i) { row.AddCell(ipRight ? ipRight->GetCell(i) : Cell()); }
        result.InsertRow(row);
    };
    // Отмечаем правые строки, для которых найдена пара; это необходимо для RIGHT/FULL JOIN.
    std::vector<bool> matched(rightRows.size(), false);
    for (const auto& row : leftRows) {
        const auto& cell = row.GetCell(iLeftIndex);
        const auto it = cell.IsNull() ? index.end() : index.find(key(cell));
        if (it != index.end()) {
            for (const auto j : it->second) { append(&row, &rightRows[j]); matched[j] = true; }
        } else if (iType == TokenType::TOK_LEFT || iType == TokenType::TOK_FULL) { append(&row, nullptr); }
    }
    if (iType == TokenType::TOK_RIGHT || iType == TokenType::TOK_FULL) {
        for (std::size_t i = 0; i < rightRows.size(); ++i) { if (!matched[i]) { append(nullptr, &rightRows[i]); } }
    }
    return result;
}

namespace {
// Общий выбор строк для UPDATE и DELETE: сначала фильтрация, затем LIMIT.
std::vector<int> SelectRows(const Table& iTable, const Expression* ipWhere, const std::optional<int>& iLimit)
{
    auto rows = ipWhere ? QueryExecutor::Filter(iTable, *ipWhere) : GetAllRowIndexes(&iTable);
    if (iLimit && static_cast<std::size_t>(*iLimit) < rows.size()) { rows.resize(*iLimit); }
    return rows;
}
}
// SELECT: выбираем строки, группируем при необходимости, определяем столбцы, сортируем, убираем повторы и ограничиваем результат.
void QueryExecutor::Execute(const Table& iTable, const SelectQuery& iQuery)
{
    // WHERE применяется до группировки, сортировки и ограничения количества результатов.
    auto rows = SelectRows(iTable, iQuery.pWhere.get(), std::nullopt);
    std::optional<Table> grouped;
    const Table* pTable = &iTable;
    std::vector<int> columns;
    std::vector<std::string> aliases;
    // При наличии агрегатов используем временную таблицу результатов группировки.
    if (iQuery.grouped) {
        if (iQuery.selectAll) { throw std::runtime_error("GROUP BY requires explicit projection"); }
        grouped = Group(iTable, rows, iQuery.groupColumns, iQuery.projections, iQuery.having);
        pTable = &*grouped;
        rows = GetAllRowIndexes(pTable);
        for (int i = 0; i < pTable->GetColumnCount(); ++i) { columns.push_back(i); }
    } else if (iQuery.selectAll) {
        for (int i = 0; i < pTable->GetColumnCount(); ++i) { columns.push_back(i); }
    } else {
        for (const auto& projection : iQuery.projections) {
            columns.push_back(ResolveColumn(iTable, projection.column)); aliases.push_back(projection.alias);
        }
    }
    if (!iQuery.orderColumn.empty()) {
        int column = GetColumnIndex(pTable, iQuery.orderColumn);
        if (column < 0 && !iQuery.grouped) {
            for (std::size_t i = 0; i < aliases.size(); ++i) {
                if (aliases[i] == iQuery.orderColumn) { if (column >= 0) { throw std::runtime_error("Ambiguous ORDER BY alias"); } column = columns[i]; }
            }
        }
        if (column < 0) { throw std::runtime_error("Unknown sort column: " + iQuery.orderColumn); }
        const auto& data = pTable->SelectAll();
        // Сортируем только номера строк, сохраняя исходные данные таблицы.
        std::stable_sort(rows.begin(), rows.end(), [&](const int iLeft, const int iRight) {
            const auto& left = data[iLeft].GetCell(column); const auto& right = data[iRight].GetCell(column);
            return iQuery.descending ? right < left : left < right;
        });
    }
    // DISTINCT убирает повторы по выбранным столбцам, затем LIMIT сокращает число строк вывода.
    if (iQuery.distinct) { RemoveDuplicateRows(pTable, columns, rows); }
    if (iQuery.limit && static_cast<std::size_t>(*iQuery.limit) < rows.size()) { rows.resize(*iQuery.limit); }
    PrintTableResult(pTable, columns, rows, aliases, false);
}
// INSERT передаёт пачку строк таблице, которая отвечает за проверку ограничений.
void QueryExecutor::Execute(Table& ioTable, const InsertQuery& iQuery)
{
    ioTable.InsertRows(iQuery.rows);
}
// UPDATE отбирает строки и применяет к ним список присваиваний.
void QueryExecutor::Execute(Table& ioTable, const UpdateQuery& iQuery)
{
    ioTable.UpdateRows(SelectRows(ioTable, iQuery.pWhere.get(), iQuery.limit), iQuery.changes);
}
// DELETE отбирает строки и удаляет их по номерам.
void QueryExecutor::Execute(Table& ioTable, const DeleteQuery& iQuery)
{
    if (!iQuery.pWhere && !iQuery.limit) { ioTable.ClearRows(); }
    else { ioTable.DeleteRows(SelectRows(ioTable, iQuery.pWhere.get(), iQuery.limit)); }
}
