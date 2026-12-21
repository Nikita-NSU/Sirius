// Интерфейс управления базами. DatabaseManager хранит активную базу и резервную копию для ROLLBACK.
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

    // Одна выбранная база и признак её наличия.
    Database _currentDatabase;
    bool _hasActiveDatabase;
    // Реестр известных баз данных.
    std::vector<std::string> _dbNames;
    // Снимок базы до BEGIN; если снимка нет, транзакция не открыта.
    std::optional<Database> _transaction;
};
