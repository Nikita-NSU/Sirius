// Структуры разобранных SQL-запросов и интерфейс исполнителя. После разбора токены текста больше не нужны.
#pragma once

#include "core.h"
#include "tokenizer.h"

#include <memory>
#include <vector>

// Predicate AST; comparison nodes are leaves, AND/OR are binary nodes.
// Узел дерева WHERE: лист сравнивает ячейку, внутренний узел объединяет два выражения через AND или OR.
struct Expression
{
    TokenType op;
    int column = -1;
    Cell value;
    // Дочерние узлы принадлежат только этому узлу и автоматически освобождаются.
    std::unique_ptr<Expression> pLeft;
    std::unique_ptr<Expression> pRight;
};

// Один столбец результата SELECT с возможной агрегатной функцией и псевдонимом.
struct Projection
{
    TokenType aggregate = TokenType::TOK_IDENTIFIER;
    std::string column;
    std::string alias;
};

// Условие HAVING проверяет значение агрегата или столбца группы.
struct GroupFilter
{
    Projection projection;
    TokenType op;
    Cell value;
};

// Bound syntax trees for SELECT and row mutations. Column names in predicates
// are resolved during parsing; execution never reads tokens.
// Все параметры SELECT после завершения синтаксического анализа.
struct SelectQuery
{
    bool selectAll = false;
    bool distinct = false;
    bool grouped = false;
    std::vector<Projection> projections;
    std::unique_ptr<Expression> pWhere;
    std::vector<std::string> groupColumns;
    std::optional<GroupFilter> having;
    std::string orderColumn;
    bool descending = false;
    std::optional<int> limit;
};
// Пачка новых строк, полученных из VALUES.
struct InsertQuery
{
    std::vector<Row> rows;
};
// Пары «номер столбца — новое значение», условие WHERE и LIMIT.
struct UpdateQuery
{
    std::vector<std::pair<int, Cell>> changes;
    std::unique_ptr<Expression> pWhere;
    std::optional<int> limit;
};
// Условие отбора и максимальное число удаляемых строк.
struct DeleteQuery
{
    std::unique_ptr<Expression> pWhere;
    std::optional<int> limit;
};

// Статические операции исполнения: отдельное состояние объекта не требуется.
class QueryExecutor
{
public:
    static void Execute(const Table& iTable, const SelectQuery& iQuery);
    static void Execute(Table& ioTable, const InsertQuery& iQuery);
    static void Execute(Table& ioTable, const UpdateQuery& iQuery);
    static void Execute(Table& ioTable, const DeleteQuery& iQuery);
    static Table Join(const Table& iLeft, const Table& iRight, const int iLeftIndex, const int iRightIndex, const TokenType iType);
    static std::vector<int> Filter(const Table& iTable, const Expression& iExpression);
    static bool Evaluate(const Row& iRow, const Expression& iExpression);
    static Table Group(const Table& iTable, const std::vector<int>& iRows,
                       const std::vector<std::string>& iGroupColumns,
                       const std::vector<Projection>& iProjections,
                       const std::optional<GroupFilter>& iHaving);
    static std::string GetLabel(const Projection& iProjection);
    static std::string Explain(const Table& iTable, const Expression* ipExpression);
};
