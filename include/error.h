// Иерархия исключений Sirius для ошибок синтаксиса, типов и выполнения. Все наследуются от стандартного std::runtime_error.
#pragma once

#include <stdexcept>
#include <string>

enum class SyntaxError
{
    UNEXPECTED_TOKEN,
    UNRECOGNIZED_DATA_TYPE,
    UNRECOGNIZED_VALUE,
    UNKNOWN_COMMAND,
    UNKNOWN_CREATE_KEYWORD,
    UNKNOWN_DROP_KEYWORD,
    UNKNOWN_SHOW_KEYWORD,
};

enum class TypeError
{
    INVALID_NUMERIC_LITERAL,
    LIMIT_NOT_INT,
    NEGATIVE_LIMIT,
};

enum class RuntimeError
{
    NO_DATABASE_SELECTED,
    TABLE_NOT_FOUND,
    COLUMN_NOT_FOUND,
};

// All diagnostics are constructed once; what() is inherited from std::runtime_error.
class SiriusException : public std::runtime_error
{
protected:
    using std::runtime_error::runtime_error;
};

class SyntaxException : public SiriusException
{
public:
    SyntaxException(const SyntaxError iCode, const int iLineNumber, const int iColumnNumber, const std::string& iErrorLexeme, const std::string& iCorrectLexeme);
};

class TypeException : public SiriusException
{
public:
    TypeException(const TypeError iCode, const int iLineNumber, const int iColumnNumber, const std::string& iErrorLexeme, const std::string& iCorrectLexeme);
};

class RuntimeException : public SiriusException
{
public:
    RuntimeException(const RuntimeError iCode, const int iLineNumber, const int iColumnNumber, const std::string& iErrorLexeme, const std::string& iCorrectLexeme);
};
