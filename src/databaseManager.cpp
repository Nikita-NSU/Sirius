#include "databaseManager.h"
#include "binaryStorage.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

DatabaseManager::DatabaseManager() : _hasActiveDatabase(false)
{
    std::string base = "./databases/";
    std::string registryPath = base + "databases.meta";

    if (!std::filesystem::exists(registryPath)) {
        return;
    }

    std::ifstream fin(registryPath);
    if (!fin) {
        return;
    }

    std::string name;
    while (std::getline(fin, name)) {
        if (!name.empty()) {
            _dbNames.push_back(name);
        }
    }

    fin.close();
}

void DatabaseManager::SaveRegistry() const
{
    std::string registryPath = "./databases/databases.meta";
    std::ofstream fout(registryPath + ".tmp");

    if (!fout) {
        throw std::runtime_error("Failed to save databases registry");
    }

    for (const auto& name : _dbNames) {
        fout << name << "\n";
    }

    fout.close();
    if (!fout) { throw std::runtime_error("Failed to write database registry"); }
    std::filesystem::rename(registryPath + ".tmp", registryPath);
}

void DatabaseManager::CreateDatabase(const std::string& iName)
{
    std::string base = "./databases/";
    std::string path = base + iName;

    if (std::filesystem::exists(path)) {
        throw std::runtime_error("Database already exists: " + iName);
    }

    std::filesystem::create_directories(base);
    std::filesystem::create_directories(path);

    _dbNames.push_back(iName);
    SaveRegistry();

    std::cout << "Database created: " << iName << "\n";
}

void DatabaseManager::DropDatabase(const std::string& iName)
{
    std::string path = "./databases/" + iName;

    if (!std::filesystem::exists(path)) {
        throw std::runtime_error("Database not found: " + iName);
    }

    std::filesystem::remove_all(path);

    for (std::size_t i = 0; i < _dbNames.size(); i++) {
        if (_dbNames[i] == iName) {
            _dbNames.erase(_dbNames.begin() + i);
            break;
        }
    }

    if (_hasActiveDatabase && _currentDatabase.GetName() == iName) {
        _hasActiveDatabase = false;
    }

    SaveRegistry();

    std::cout << "Database dropped: " << iName << "\n";
}

void DatabaseManager::UseDatabase(const std::string& iName)
{
    std::string path = "./databases/" + iName;

    if (!std::filesystem::exists(path)) {
        throw std::runtime_error("Database does not exist: " + iName);
    }

    if (_hasActiveDatabase && _currentDatabase.GetName() == iName) { return; }
    if (_hasActiveDatabase) { _currentDatabase.SaveDatabase(); }
    Database next(iName, path);
    next.LoadDatabase();
    _currentDatabase = std::move(next);
    _hasActiveDatabase = true;

    std::cout << "Using database: " << iName << "\n";
}

Database* DatabaseManager::GetCurrentDatabase()
{
    if (!_hasActiveDatabase) {
        throw std::runtime_error("No database selected");
    }

    return &_currentDatabase;
}

std::vector<std::string> DatabaseManager::ListDatabases() const
{
    return _dbNames;
}

bool DatabaseManager::HasActiveDatabase() const { return _hasActiveDatabase; }
bool DatabaseManager::InTransaction() const { return _transaction.has_value(); }
void DatabaseManager::Begin()
{
    if (_transaction) { throw std::runtime_error("Transaction already active"); }
    _transaction = *GetCurrentDatabase();
}
void DatabaseManager::Commit()
{
    if (!_transaction) { throw std::runtime_error("No active transaction"); }
    BinaryStorage::Save(*GetCurrentDatabase());
    _transaction.reset();
}
void DatabaseManager::Rollback()
{
    if (!_transaction) { throw std::runtime_error("No active transaction"); }
    _currentDatabase = std::move(*_transaction);
    _transaction.reset();
}
