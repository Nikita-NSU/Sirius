#include "tokenizer.h"

#include <cctype>
#include <stdexcept>
#include <unordered_map>

static const std::unordered_map<std::string, TokenType> KEYWORD_TABLE = {
    {"CREATE",    TokenType::TOK_CREATE},
    {"DROP",      TokenType::TOK_DROP},
    {"SHOW",      TokenType::TOK_SHOW},
    {"SAVE",      TokenType::TOK_SAVE},
    {"LOAD",      TokenType::TOK_LOAD},
    {"TABLE",     TokenType::TOK_TABLE},
    {"TABLES",    TokenType::TOK_TABLES},
    {"RENAME",    TokenType::TOK_RENAME},
    {"COLUMN",    TokenType::TOK_COLUMN},
    {"COLUMNS",   TokenType::TOK_COLUMNS},
    {"DATABASE",  TokenType::TOK_DATABASE},
    {"DATABASES", TokenType::TOK_DATABASES},
    {"USE",       TokenType::TOK_USE},
    {"INSERT",    TokenType::TOK_INSERT},
    {"INTO",      TokenType::TOK_INTO},
    {"VALUES",    TokenType::TOK_VALUES},
    {"SELECT",    TokenType::TOK_SELECT},
    {"FROM",      TokenType::TOK_FROM},
    {"DELETE",    TokenType::TOK_DELETE},
    {"TRUNCATE",  TokenType::TOK_TRUNCATE},
    {"UPDATE",    TokenType::TOK_UPDATE},
    {"AS",        TokenType::TOK_AS},
    {"DISTINCT",  TokenType::TOK_DISTINCT},
    {"SET",       TokenType::TOK_SET},
    {"WHERE",     TokenType::TOK_WHERE},
    {"LIMIT",     TokenType::TOK_LIMIT},
    {"LIKE",      TokenType::TOK_LIKE},
    {"ORDER",     TokenType::TOK_ORDER},
    {"BY",        TokenType::TOK_BY},
    {"TO",        TokenType::TOK_TO},
    {"JOIN",      TokenType::TOK_JOIN},
    {"INNER",     TokenType::TOK_INNER},
    {"LEFT",      TokenType::TOK_LEFT},
    {"RIGHT",     TokenType::TOK_RIGHT},
    {"FULL",      TokenType::TOK_FULL},
    {"OUTER",     TokenType::TOK_OUTER},
    {"ALTER",     TokenType::TOK_ALTER},
    {"ADD",       TokenType::TOK_ADD},
    {"ON",        TokenType::TOK_ON},
    {"ASC",       TokenType::TOK_ASC},
    {"DESC",      TokenType::TOK_DESC},
    {"COUNT",     TokenType::TOK_COUNT},
    {"SUM",       TokenType::TOK_SUM},
    {"AVG",       TokenType::TOK_AVG},
    {"MIN",       TokenType::TOK_MIN},
    {"MAX",       TokenType::TOK_MAX},
    {"INT",       TokenType::TOK_INT},
    {"DOUBLE",    TokenType::TOK_DOUBLE},
    {"STRING",    TokenType::TOK_STRING_TYPE},
    {"BOOL",      TokenType::TOK_BOOL},
    {"AND",       TokenType::TOK_AND},
    {"OR",        TokenType::TOK_OR},
    {"IS",        TokenType::TOK_IS},
    {"FOREIGN", TokenType::TOK_FOREIGN},
    {"REFERENCES", TokenType::TOK_REFERENCES},
    {"INDEX", TokenType::TOK_INDEX},
    {"GROUP", TokenType::TOK_GROUP},
    {"HAVING", TokenType::TOK_HAVING},
    {"BEGIN", TokenType::TOK_BEGIN},
    {"COMMIT", TokenType::TOK_COMMIT},
    {"ROLLBACK", TokenType::TOK_ROLLBACK},
    {"BINARY", TokenType::TOK_BINARY},
    {"EXPLAIN", TokenType::TOK_EXPLAIN},
    {"PRIMARY", TokenType::TOK_PRIMARY},
    {"KEY", TokenType::TOK_KEY},
    {"UNIQUE", TokenType::TOK_UNIQUE},
    {"NOT",       TokenType::TOK_NOT},
    {"TRUE",      TokenType::TOK_TRUE},
    {"FALSE",     TokenType::TOK_FALSE},
    {"NULL",      TokenType::TOK_NULL},
};

static TokenType CheckKeyword(const std::string& iWord)
{
    auto it = KEYWORD_TABLE.find(iWord);
    return (it != KEYWORD_TABLE.end()) ? it->second : TokenType::TOK_IDENTIFIER;
}

//====================================================================== TOKEN ======================================================================

Token::Token() : _type(TokenType::UNKOWN), _lexeme(""), _line(0), _column(0)
{
}

Token::Token(const TokenType iType, const std::string& iLexeme, const int iLine, const int iColumn) : _type(iType), _lexeme(iLexeme), _line(iLine), _column(iColumn)
{
}

TokenType Token::GetType() const
{
    return _type;
}

std::string Token::GetLexeme() const
{
    return _lexeme;
}

int Token::GetLine() const
{
    return _line;
}

int Token::GetColumn() const
{
    return _column;
}

//====================================================================== TOKENIZER ======================================================================

Tokenizer::Tokenizer(const std::string& iText, const int iStartLine) : _input(iText), _position(0), _line(iStartLine), _column(1)
{
}

char Tokenizer::GetCurrentChar() const
{
    if (_position >= _input.length()) {
        return '\0';
    }

    return _input[_position];
}

void Tokenizer::Advance()
{
    if (GetCurrentChar() == '\n') {
        _line++;
        _column = 1;
    } else {
        _column++;
    }

    _position++;
}

void Tokenizer::SkipWhiteSpace()
{
    while (std::isspace(static_cast<unsigned char>(GetCurrentChar()))) {
        Advance();
    }
}

Token Tokenizer::NextToken()
{
    SkipWhiteSpace();

    int tokenLine = _line;
    int tokenColumn = _column;

    char ch = GetCurrentChar();

    if (ch == '\0') {
        return Token(TokenType::TOK_END_OF_FILE, "", tokenLine, tokenColumn);
    }

    if (std::isalpha(static_cast<unsigned char>(ch)) || ch == '_') {
        std::string word;

        while (std::isalnum(static_cast<unsigned char>(GetCurrentChar())) || GetCurrentChar() == '_') {
            word += std::toupper(static_cast<unsigned char>(GetCurrentChar()));
            Advance();
        }

        TokenType type = CheckKeyword(word);
        return Token(type, word, tokenLine, tokenColumn);
    }

    if (std::isdigit(static_cast<unsigned char>(ch)) || (ch == '-' && ( _position + 1 < _input.size() ) && std::isdigit(static_cast<unsigned char>(_input[_position + 1])))) {
        std::string number;

        if (ch == '-') {
            number += ch;
            Advance();
        }

        while (std::isdigit(static_cast<unsigned char>(GetCurrentChar()))) {
            number += GetCurrentChar();
            Advance();
        }

        if (GetCurrentChar() == '.') {
            number += '.';
            Advance();

            while (std::isdigit(static_cast<unsigned char>(GetCurrentChar()))) {
                number += GetCurrentChar();
                Advance();
            }
        }

        if (GetCurrentChar() == 'e' || GetCurrentChar() == 'E') {
            number += GetCurrentChar(); Advance();
            if (GetCurrentChar() == '+' || GetCurrentChar() == '-') { number += GetCurrentChar(); Advance(); }
            if (!std::isdigit(static_cast<unsigned char>(GetCurrentChar()))) { throw std::runtime_error("Invalid exponent"); }
            while (std::isdigit(static_cast<unsigned char>(GetCurrentChar()))) { number += GetCurrentChar(); Advance(); }
        }
        return Token(TokenType::TOK_NUMBER, number, tokenLine, tokenColumn);
    }

    if (ch == '"' || ch == '\'') {
        const char quote = ch;
        Advance();

        std::string str;
        while (GetCurrentChar() != '\0') {
            const char current = GetCurrentChar();
            Advance();
            if (current == quote) {
                if (GetCurrentChar() == quote) { str += quote; Advance(); }
                else { return Token(TokenType::TOK_STRING, str, tokenLine, tokenColumn); }
            } else { str += current; }
        }
        throw std::runtime_error("Unclosed string literal");
    }

    if (ch == '=' && ( _position + 1 < _input.size() ) && _input[_position + 1] == '=') {
        Advance(); Advance();
        return Token(TokenType::TOK_EQUAL_EQUAL, "==", tokenLine, tokenColumn);
    }

    if (ch == '!' && ( _position + 1 < _input.size() ) && _input[_position + 1] == '=') {
        Advance(); Advance();
        return Token(TokenType::TOK_NOT_EQUAL, "!=", tokenLine, tokenColumn);
    }

    if (ch == '>' && ( _position + 1 < _input.size() ) && _input[_position + 1] == '=') {
        Advance(); Advance();
        return Token(TokenType::TOK_GREATER_EQUAL, ">=", tokenLine, tokenColumn);
    }

    if (ch == '<' && ( _position + 1 < _input.size() ) && _input[_position + 1] == '=') {
        Advance(); Advance();
        return Token(TokenType::TOK_LESS_EQUAL, "<=", tokenLine, tokenColumn);
    }

    Advance();

    switch (ch) {
        case '=' : return Token(TokenType::TOK_EQUAL, "=", tokenLine, tokenColumn);
        case '>' : return Token(TokenType::TOK_GREATER, ">", tokenLine, tokenColumn);
        case '<' : return Token(TokenType::TOK_LESS, "<", tokenLine, tokenColumn);
        case '(' : return Token(TokenType::TOK_LPAREN, "(", tokenLine, tokenColumn);
        case ')' : return Token(TokenType::TOK_RPAREN, ")", tokenLine, tokenColumn);
        case ',' : return Token(TokenType::TOK_COMMA, ",", tokenLine, tokenColumn);
        case '*' : return Token(TokenType::TOK_STAR, "*", tokenLine, tokenColumn);
        case ':' : return Token(TokenType::TOK_COLON, ":", tokenLine, tokenColumn);
        case ';' : return Token(TokenType::TOK_SEMICOLON, ";", tokenLine, tokenColumn);
        case '.' : return Token(TokenType::TOK_DOT, ".", tokenLine, tokenColumn);
    }

    return Token(TokenType::UNKOWN, std::string(1, ch), tokenLine, tokenColumn);
}
