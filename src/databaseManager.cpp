// Управление каталогом баз данных и одной активной базой. Транзакция реализована снимком объекта Database в памяти.
#include "databaseManager.h"
#include "binaryStorage.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

// При создании менеджера читаем реестр имён, но ещё не выбираем активную базу.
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

// Пишем реестр во временный файл, затем заменяем прежний после успешной записи.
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

// CREATE DATABASE создаёт каталог для новой базы и добавляет имя в реестр.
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

// DROP DATABASE удаляет каталог и имя из реестра; если это активная база, выбор сбрасывается.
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

// USE переключает активную базу, предварительно сохраняя прежнюю при необходимости.
void DatabaseManager::UseDatabase(const std::string& iName)
{
    std::string path = "./databases/" + iName;

    if (!std::filesystem::exists(path)) {
        throw std::runtime_error("Database does not exist: " + iName);
    }

    if (_hasActiveDatabase && _currentDatabase.GetName() == iName) { return; }
    if (_hasActiveDatabase) { _currentDatabase.SaveDatabase(); }
    // Загружаем новую базу во временный объект; заменяем текущую только после успешной загрузки.
    Database next(iName, path);
    next.LoadDatabase();
    _currentDatabase = std::move(next);
    _hasActiveDatabase = true;

    std::cout << "Using database: " << iName << "\n";
}

// Возвращает указатель на активную базу; без USE работать с таблицами нельзя.
Database* DatabaseManager::GetCurrentDatabase()
{
    if (!_hasActiveDatabase) {
        throw std::runtime_error("No database selected");
    }

    return &_currentDatabase;
}

// Возвращает список имён зарегистрированных баз.
std::vector<std::string> DatabaseManager::ListDatabases() const
{
    return _dbNames;
}

// Флаг выбранной базы; не следует обращаться к объекту базы, если выбора нет.
bool DatabaseManager::HasActiveDatabase() const { return _hasActiveDatabase; }
// Наличие сохранённого снимка означает открытую транзакцию.
bool DatabaseManager::InTransaction() const { return _transaction.has_value(); }
// BEGIN копирует всю активную базу в optional. Вложенные транзакции запрещены.
void DatabaseManager::Begin()
{
    if (_transaction) { throw std::runtime_error("Transaction already active"); }
    _transaction = *GetCurrentDatabase();
}
// COMMIT записывает всю изменённую базу в бинарный файл, затем удаляет снимок.
void DatabaseManager::Commit()
{
    if (!_transaction) { throw std::runtime_error("No active transaction"); }
    BinaryStorage::Save(*GetCurrentDatabase());
    _transaction.reset();
}
// ROLLBACK перемещает сохранённый снимок обратно в активную базу без записи изменений на диск.
void DatabaseManager::Rollback()
{
    if (!_transaction) { throw std::runtime_error("No active transaction"); }
    _currentDatabase = std::move(*_transaction);
    _transaction.reset();
}
