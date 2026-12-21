// Типы токенов SQL и интерфейс лексического анализатора. Токен хранит вид, текст и координаты в исходной команде.
#pragma once

#include <cstddef>
#include <string>

// Перечисление всех распознаваемых лексем: ключевые слова, символы, литералы и идентификаторы.
enum class TokenType
{
    // ----- Literals & Identifiers -----
    TOK_IDENTIFIER,        // table names, column names
    TOK_NUMBER,            // 10, 20, -5
    TOK_STRING,            // "Dev"
    TOK_TRUE,              // true
    TOK_FALSE,             // false
    TOK_NULL,              // NULL

    // ----- Database Commands -----
    TOK_CREATE,            // CREATE
    TOK_DROP,              // DROP
    TOK_SHOW,              // SHOW
    TOK_SAVE,              // SAVE
    TOK_LOAD,              // LOAD
    TOK_DATABASE,          // DATABASE
    TOK_DATABASES,         // DATABASES
    TOK_USE,               // USE

    // ----- Table Keywords -----
    TOK_TABLE,             // TABLE
    TOK_TABLES,            // TABLES
    TOK_RENAME,            // RENAME
    TOK_COLUMN,            // COLUMN
    TOK_COLUMNS,           // COLUMNS

    // ----- Data Operations -----
    TOK_INSERT,            // INSERT
    TOK_INTO,              // INTO
    TOK_VALUES,            // VALUES
    TOK_SELECT,            // SELECT
    TOK_FROM,              // FROM
    TOK_DELETE,            // DELETE
    TOK_TRUNCATE,          // TRUNCATE
    TOK_UPDATE,            // UPDATE
    TOK_AS,                // AS
    TOK_DISTINCT,          // DISTINCT
    TOK_SET,               // SET
    TOK_WHERE,             // WHERE
    TOK_LIMIT,             // LIMIT
    TOK_LIKE,              // LIKE
    TOK_ORDER,             // ORDER
    TOK_BY,                // BY
    TOK_TO,                // TO
    TOK_ASC,               // ASCENDING
    TOK_DESC,              // DASCEDNING
    TOK_JOIN,              // JOIN
    TOK_INNER,             // INNER
    TOK_LEFT,              // LEFT
    TOK_RIGHT,             // RIGHT
    TOK_FULL,              // FULL
    TOK_OUTER,             // OUTTER
    TOK_ALTER,             // ALTER
    TOK_ADD,               // ADD
    TOK_ON,                // ON

    // ----- Aggreate Functions -----
    TOK_COUNT,             // COUNT
    TOK_AVG,               // AVERAGE
    TOK_SUM,               // SUM
    TOK_MIN,               // MINIMUM
    TOK_MAX,               // MAXIMUM

    // ----- Data Types -----
    TOK_INT,               // INT
    TOK_DOUBLE,            // DOUBLE
    TOK_STRING_TYPE,       // STRING
    TOK_BOOL,              // BOOL

    // ----- Logical Operators -----
    TOK_EQUAL_EQUAL,       // ==
    TOK_NOT_EQUAL,         // !=
    TOK_EQUAL,             // =
    TOK_GREATER,           // >
    TOK_LESS,              // <
    TOK_GREATER_EQUAL,     // >=
    TOK_LESS_EQUAL,        // <=
    TOK_AND,               // AND
    TOK_OR,                // OR
    TOK_IS,
    TOK_FOREIGN, TOK_REFERENCES, TOK_INDEX, TOK_GROUP, TOK_HAVING,
    TOK_BEGIN, TOK_COMMIT, TOK_ROLLBACK, TOK_BINARY, TOK_EXPLAIN,
    TOK_PRIMARY,
    TOK_KEY,
    TOK_UNIQUE,
    TOK_NOT,               // NOT

    // ----- Symbols -----
    TOK_LPAREN,            // (
    TOK_RPAREN,            // )
    TOK_COMMA,             // ,
    TOK_STAR,              // *
    TOK_COLON,             // :
    TOK_SEMICOLON,         // ;
    TOK_DOT,               // .

    // ----- End Marker -----
    TOK_END_OF_FILE,
    UNKOWN
};

// Одна лексема с текстом и позицией; координаты нужны для сообщений об ошибках.
class Token
{
public:
    Token();
    Token(const TokenType iType, const std::string& iLexeme, const int iLine, const int iColumn);

    TokenType GetType() const;
    std::string GetLexeme() const;
    int GetLine() const;
    int GetColumn() const;

private:
    TokenType _type;
    std::string _lexeme;
    // Координаты лексемы в исходном тексте.
    int _line;
    int _column;
};

// Последовательно читает исходный SQL и выдаёт готовые токены по запросу Parser.
class Tokenizer
{
public:
    Tokenizer(const std::string& iText, const int iStartLine = 1);
    Token NextToken();

private:
    char GetCurrentChar() const;
    void Advance();
    void SkipWhiteSpace();

    // Исходная команда и позиция текущего символа.
    std::string _input;
    size_t _position;
    // Координаты лексемы в исходном тексте.
    int _line;
    int _column;
};
