#include "session.h"
#include "parser.h"

#include <chrono>
#include <iostream>
#include <stdexcept>

void Session::ExecuteStatement(const bool iInteractive)
{
    const auto start = std::chrono::steady_clock::now();
    try {
        Tokenizer tokenizer(_command, _commandStartLine);
        const auto type = tokenizer.NextToken().GetType();
        if (type == TokenType::TOK_BEGIN || type == TokenType::TOK_COMMIT || type == TokenType::TOK_ROLLBACK) {
            if (tokenizer.NextToken().GetType() != TokenType::TOK_SEMICOLON) { throw std::runtime_error("Expected transaction command followed by ;"); }
            if (type == TokenType::TOK_BEGIN) { _manager.Begin(); }
            else if (type == TokenType::TOK_COMMIT) { _manager.Commit(); }
            else { _manager.Rollback(); }
        } else {
            const bool dml = type == TokenType::TOK_INSERT || type == TokenType::TOK_UPDATE || type == TokenType::TOK_DELETE || type == TokenType::TOK_TRUNCATE;
            const bool read = type == TokenType::TOK_SELECT || type == TokenType::TOK_SHOW || type == TokenType::TOK_EXPLAIN;
            if (_manager.InTransaction() && !dml && !read) { throw std::runtime_error("Only DML and read queries are supported inside a transaction"); }
            Database* pDb = _manager.HasActiveDatabase() ? _manager.GetCurrentDatabase() : nullptr;
            const bool refs = pDb && pDb->HasReferences();
            const bool schema = type == TokenType::TOK_RENAME || type == TokenType::TOK_ALTER || (type == TokenType::TOK_DROP && tokenizer.NextToken().GetType() == TokenType::TOK_TABLE);
            std::optional<Database> backup;
            if (refs && (dml || schema)) { backup = *pDb; }
            try {
                Parser parser(_command, _commandStartLine);
                parser.Parse(_manager);
                if (backup) { pDb->ValidateReferences(); }
            } catch (...) {
                if (backup) { *pDb = std::move(*backup); }
                throw;
            }
        }
        if (_timer) {
            const auto elapsed = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start);
            std::cout << "Time: " << elapsed.count() << " ms\n";
        }
    } catch (const std::exception& iError) {
        if (!iInteractive) { throw; }
        std::cerr << iError.what() << '\n';
    }
    _command.clear();
    _commandStartLine = _currentLine;
}

void Session::ProcessLine(const std::string& iLine, const bool iInteractive)
{
    if (iLine.find('\0') != std::string::npos) { throw std::runtime_error("NUL in input"); }
    for (std::size_t index = 0; index < iLine.size(); ++index) {
        const char ch = iLine[index];
        if (_quote == '\0' && ch == '-' && index + 1 < iLine.size() && iLine[index + 1] == '-') { break; }
        _command += ch;
        if (_quote != '\0') {
            if (ch == _quote) {
                if (index + 1 < iLine.size() && iLine[index + 1] == _quote) { _command += iLine[++index]; }
                else { _quote = '\0'; }
            }
        } else if (ch == '\'' || ch == '"') {
            _quote = ch;
        } else if (ch == ';') {
            ExecuteStatement(iInteractive);
        }
    }
    _command += '\n';
    ++_currentLine;
    if (!HasPendingStatement()) {
        _command.clear();
        _commandStartLine = _currentLine;
    }
}

bool Session::HasPendingStatement() const
{
    return _quote != '\0' || _command.find_first_not_of(" \t\r\n") != std::string::npos;
}

void Session::Finish() const
{
    if (_manager.InTransaction()) { throw std::runtime_error("Uncommitted transaction discarded"); }
    if (HasPendingStatement()) { throw std::runtime_error("Unterminated statement or string"); }
}

void Session::SetTimer(const bool iEnabled)
{
    _timer = iEnabled;
}
