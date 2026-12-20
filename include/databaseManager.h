#pragma once

#include "core.h"
#include <vector>
#include <string>

class DatabaseManager
{
public:
    DatabaseManager();

    void CreateDatabase(const std::string& iName);
    void DropDatabase(const std::string& iName);
    void UseDatabase(const std::string& iName);

    Database* GetCurrentDatabase();
    bool HasActiveDatabase() const;
    bool InTransaction() const;
    void Begin();
    void Commit();
    void Rollback();

    std::vector<std::string> ListDatabases() const;

private:
    void SaveRegistry() const;

    Database _currentDatabase;
    bool _hasActiveDatabase;
    std::vector<std::string> _dbNames;
    std::optional<Database> _transaction;
};
