#pragma once

#include "core.h"
#include "tokenizer.h"

#include <memory>
#include <vector>

// Predicate AST; comparison nodes are leaves, AND/OR are binary nodes.
struct Expression
{
    TokenType op;
    int column = -1;
    Cell value;
    std::unique_ptr<Expression> pLeft;
    std::unique_ptr<Expression> pRight;
};

struct Projection
{
    TokenType aggregate = TokenType::TOK_IDENTIFIER;
    std::string column;
    std::string alias;
};

struct GroupFilter
{
    Projection projection;
    TokenType op;
    Cell value;
};

// Bound syntax trees for SELECT and row mutations. Column names in predicates
// are resolved during parsing; execution never reads tokens.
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
struct InsertQuery
{
    std::vector<Row> rows;
};
struct UpdateQuery
{
    std::vector<std::pair<int, Cell>> changes;
    std::unique_ptr<Expression> pWhere;
    std::optional<int> limit;
};
struct DeleteQuery
{
    std::unique_ptr<Expression> pWhere;
    std::optional<int> limit;
};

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
