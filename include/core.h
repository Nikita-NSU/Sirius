// Описание модели данных Sirius. Иерархия композиции: Database содержит Table, Table содержит Column и Row, Row содержит Cell.
#pragma once

#include <string>
#include <vector>
#include <variant>
#include <unordered_map>
#include <optional>
#include <utility>
#include <memory>

class BPlusTree;
class BinaryStorage;

// Перечень допустимых типов столбцов, NONE соответствует NULL.
enum class DataType
{
    NONE,
    INT,
    DOUBLE,
    STRING,
    BOOL
};

// Храним значение без ручного управления памятью через std::variant.
using Value = std::variant<std::monostate, int, double, std::string, bool>;

// Результат сверки строки со схемой.
enum class ValidationResult
{
    OK,
    COUNT_MISMATCH,
    TYPE_MISMATCH
};

// Описание столбца: схема, тип и ограничения.
class Column
{
public:
    Column(const std::string& iName, const DataType iType, const bool iPrimary = false, const bool iUnique = false, const bool iNotNull = false);

    std::string GetName() const;
    void SetName(const std::string iNewName);
    DataType GetType() const;
    bool IsPrimary() const;
    bool IsUnique() const;
    bool IsNotNull() const;
    void SetReference(const std::string& iTable, const std::string& iColumn);
    const std::string& GetReferenceTable() const;
    const std::string& GetReferenceColumn() const;
    void SetIndexName(const std::string& iName);
    const std::string& GetIndexName() const;

private:
    std::string _columnName;
    DataType _type;
    bool _primary;
    bool _unique;
    bool _notNull;
    // Метаданные внешнего ключа и явно созданного индекса.
    std::string _referenceTable, _referenceColumn, _indexName;
};

// Одно значение любого поддерживаемого типа или NULL.
class Cell
{
public:
    Cell();
    Cell(const int iValue);
    Cell(const double iValue);
    Cell(const std::string& iValue);
    Cell(const bool iValue);

    DataType GetType() const;
    bool IsNull() const;

    int GetInt() const;
    double GetDouble() const;
    const std::string& GetString() const;
    bool GetBool() const;

    bool IsInt() const;
    bool IsDouble() const;
    bool IsString() const;
    bool IsBool() const;

    std::string ToString() const;

    bool operator==(const Cell& iOther) const;
    bool operator!=(const Cell& iOther) const;
    bool operator<(const Cell& iOther) const;
    bool operator>(const Cell& iOther) const;
    bool operator<=(const Cell& iOther) const;
    bool operator>=(const Cell& iOther) const;

private:
    // variant хранит ровно один из допустимых типов.
    Value _value;
};

// Строка таблицы; порядок ячеек соответствует порядку столбцов.
class Row
{
public:
    void AddCell(const Cell& iCell);

    void SetCell(const int iIndex, const Cell& iCell);

    const Cell& GetCell(const int iIndex) const;

    int GetCellCount() const;

    void DropCell(const int iIndex);

private:
    // Вектор позволяет обращаться к значению по номеру столбца.
    std::vector<Cell> _cells;
};

// Таблица объединяет схему, данные и индексы; методы контролируют корректность изменений.
class Table
{
public:
    Table(const std::string& iName);
    Table(const std::string& iName, const std::string& iStructurePath, const std::string& iDataPath);

    std::string GetName() const;
    void SetName(const std::string iNewName);

    void AddColumn(const Column& iColumn);

    Column& GetColumn(const int iIndex);
    const Column& GetColumn(const int iIndex) const;
    void CreateIndex(const int iColumn, const std::string& iName);
    void DropIndex(const int iColumn);
    std::optional<std::vector<int>> FindRange(const int iColumn, const Cell& iValue, const bool iLower, const bool iInclusive) const;
    int GetColumnCount() const;
    std::string GetColumnName(const int iIndex) const;
    DataType GetColumnType(const int iIndex) const;
    void DropColumn(const int iIndex);

    int GetRowCount() const;

    ValidationResult ValidateRow(const Row& iRow) const;
    ValidationResult InsertRow(const Row& iRow);
    void InsertRows(const std::vector<Row>& iRows);
    void UpdateRows(const std::vector<int>& iRows, const std::vector<std::pair<int, Cell>>& iChanges);
    std::optional<std::vector<int>> FindIndexedRows(const int iColumn, const Cell& iValue) const;
    void ValidateConstraints() const;

    Row* GetRow(const int iRowIndex);

    void DeleteRows(const std::vector<int>& iIndexes);
    void ClearRows();

    const std::vector<Row>& SelectAll() const;

    void SetStructurePath(const std::string& iPath);
    void SetDataPath(const std::string& iPath);

    bool SaveStructureToFile() const;
    bool LoadStructureFromFile();

    bool SaveDataToFile() const;
    bool LoadDataFromFile();

private:
    void RebuildIndexes() const;
    void RebuildRangeIndexes() const;
    void CheckConstraints(const Row& iRow) const;
    static std::string MakeIndexKey(const Cell& iValue);

    std::string _tableName;
    // Схема таблицы.
    std::vector<Column> _columns;
    // Данные в оперативной памяти.
    std::vector<Row> _rows;
    std::string _structureFilePath;
    std::string _dataFilePath;
    // Хеш-индексы уникальных значений: номер столбца → значение → номер строки.
    mutable std::unordered_map<int, std::unordered_map<std::string, int>> _indexes;
    // Флаг устаревания: индекс перестраивается только при необходимости.
    mutable bool _indexesDirty = true;
    // Явно созданные B+ индексы для поиска равенств и диапазонов.
    mutable std::unordered_map<int, std::shared_ptr<const BPlusTree>> _rangeIndexes;
    mutable bool _rangeDirty = true;
};

// База содержит таблицы и отвечает за их хранение и ссылочную целостность.
class Database
{
public:
    Database();
    Database(const std::string& iName, const std::string& iFolderPath);

    std::string GetName() const;
    Table* GetTable(const std::string& iTableName);

    bool CreateTable(const std::string& iTableName);
    void DropTable(const std::string& iTableName);

    std::vector<std::string> ListTables() const;

    void LoadDatabase();
    void SaveDatabase() const;
    bool HasReferences() const;
    void ValidateReferences() const;
    void CreateIndex(const std::string& iName, const std::string& iTable, const std::string& iColumn);
    void DropIndex(const std::string& iName);

private:
    // Разрешаем классу хранения напрямую читать и восстанавливать закрытые поля базы.
    friend class BinaryStorage;

    std::string _databaseName;
    // Таблицы, принадлежащие данной базе.
    std::vector<Table> _tables;
    std::string _databaseFolderPath;
};
