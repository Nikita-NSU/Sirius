// Формирование сообщений об ошибках SQL. Текст исключения строится один раз при его создании.
#include "error.h"

namespace {
// Промежуточное описание ошибки: код, заголовок и поясняющее сообщение.
struct ErrorInfo
{
    const char* pCode;
    const char* pTitle;
    std::string message;
};

// Преобразует код синтаксической ошибки в понятное человеку описание.
ErrorInfo Describe(const SyntaxError iCode, const std::string& iErrorLexeme, const std::string& iCorrectLexeme)
{
    switch (iCode) {
        case SyntaxError::UNEXPECTED_TOKEN:
            return {"UNEXPECTED_TOKEN", "SYNTAX ERROR: Unexpected token", "Unexpected token '" + iErrorLexeme + "', expected '" + iCorrectLexeme + "'."};
        case SyntaxError::UNRECOGNIZED_DATA_TYPE:
            return {"UNRECOGNIZED_DATA_TYPE", "SYNTAX ERROR: Unrecognized data type", "'" + iErrorLexeme + "' is not a recognized data type. Expected INT, STRING, FLOAT or BOOL."};
        case SyntaxError::UNRECOGNIZED_VALUE:
            return {"UNRECOGNIZED_VALUE", "SYNTAX ERROR: Unrecognized value token", "'" + iErrorLexeme + "' is not a valid value token."};
        case SyntaxError::UNKNOWN_COMMAND:
            return {"UNKOWN_COMMAND", "SYNTAX ERROR: Unknown command", "'" + iErrorLexeme + "' is not a recognized command."};
        case SyntaxError::UNKNOWN_CREATE_KEYWORD:
            return {"UNKOWN_CREATE_KEYWORD", "SYNTAX ERROR: Unknown keyword after CREATE", "Unexpected token '" + iErrorLexeme + "' after CREATE. Expected TABLE or DATABASE."};
        case SyntaxError::UNKNOWN_DROP_KEYWORD:
            return {"UNKOWN_DROP_KEYWORD", "SYNTAX ERROR: Unknown keyword after DROP", "Unexpected token '" + iErrorLexeme + "' after DROP. Expected TABLE or DATABASE."};
        case SyntaxError::UNKNOWN_SHOW_KEYWORD:
            return {"UNKOWN_SHOW_KEYWORD", "SYNTAX ERROR: Unknown keyword after SHOW", "Unexpected token '" + iErrorLexeme + "' after SHOW. Expected TABLES, DATABASES or COLUMNS."};
    }
    return {"UNKNOWN", "SYNTAX ERROR: Unknown", "An unknown syntax error occurred."};
}

// Формирует диагностику неверного числового литерала или ограничения LIMIT.
ErrorInfo Describe(const TypeError iCode, const std::string& iErrorLexeme, const std::string&)
{
    switch (iCode) {
        case TypeError::INVALID_NUMERIC_LITERAL:
            return {"INVALID_NUMERIC_LITERAL", "TYPE ERROR: Invalid numeric literal", "'" + iErrorLexeme + "' is not a valid numeric literal. Expected a valid INT or FLOAT value."};
        case TypeError::LIMIT_NOT_INT:
            return {"LIMIT_NOT_INT", "TYPE ERROR: Invalid LIMIT value", "LIMIT value '" + iErrorLexeme + "' is not valid. LIMIT requires an INT."};
        case TypeError::NEGATIVE_LIMIT:
            return {"NEGATIVE_LIMIT", "TYPE ERROR : NEGATIVE LIMIT", "LIMIT value '" + iErrorLexeme + "' should not be negative."};
    }
    return {"UNKNOWN", "TYPE ERROR: Unknown", "An unknown type error occurred."};
}

// Описывает ошибки обращения к отсутствующей базе, таблице или столбцу.
ErrorInfo Describe(const RuntimeError iCode, const std::string& iErrorLexeme, const std::string& iCorrectLexeme)
{
    switch (iCode) {
        case RuntimeError::NO_DATABASE_SELECTED:
            return {"NO_DATABASE_SELECTED", "RUNTIME ERROR: No database selected", "No database is currently selected. Use 'USE <database_name>' before running '" + iErrorLexeme + "'."};
        case RuntimeError::TABLE_NOT_FOUND:
            return {"TABLE_NOT_FOUND", "RUNTIME ERROR: Table not found", "Table '" + iErrorLexeme + "' does not exist in Database '" + iCorrectLexeme + "'. "};
        case RuntimeError::COLUMN_NOT_FOUND:
            return {"COLUMN_NOT_FOUND", "RUNTIME ERROR: Column not found", "Column '" + iErrorLexeme + "' does not exist in Table '" + iCorrectLexeme + "'. "};
    }
    return {"UNKNOWN", "RUNTIME ERROR: Unknown", "An unknown runtime error occurred."};
}

// Общий формат диагностики для всех трёх видов исключений.
std::string FormatError(const char* ipCategory, const ErrorInfo& iInfo, const int iLine, const int iColumn)
{
    const std::string divider = "============================================================\n";
    return "\n" + divider + iInfo.pTitle + "\nCODE: E-" + ipCategory + "-" + iInfo.pCode
        + "\nMESSAGE: " + iInfo.message + "\nLINE: " + std::to_string(iLine)
        + ", COLUMN: " + std::to_string(iColumn) + "\n" + divider;
}
}

// Передаёт сформированный текст в базовый класс SiriusException.
SyntaxException::SyntaxException(const SyntaxError iCode, const int iLineNumber, const int iColumnNumber, const std::string& iErrorLexeme, const std::string& iCorrectLexeme)
    : SiriusException(FormatError("SYNTAX", Describe(iCode, iErrorLexeme, iCorrectLexeme), iLineNumber, iColumnNumber))
{
}

// Конструктор исключения для несовместимого или недопустимого типа значения.
TypeException::TypeException(const TypeError iCode, const int iLineNumber, const int iColumnNumber, const std::string& iErrorLexeme, const std::string& iCorrectLexeme)
    : SiriusException(FormatError("TYPE", Describe(iCode, iErrorLexeme, iCorrectLexeme), iLineNumber, iColumnNumber))
{
}

// Конструктор исключения для ошибки при работе с объектами базы.
RuntimeException::RuntimeException(const RuntimeError iCode, const int iLineNumber, const int iColumnNumber, const std::string& iErrorLexeme, const std::string& iCorrectLexeme)
    : SiriusException(FormatError("RUNTIME", Describe(iCode, iErrorLexeme, iCorrectLexeme), iLineNumber, iColumnNumber))
{
}
