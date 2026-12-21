// Основная модель СУБД: столбцы, ячейки, строки, таблицы и базы. Здесь реализованы ограничения, индексы и текстовое хранение.
#include "core.h"
#include "bPlusTree.h"
#include "binaryStorage.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <stdexcept>
#include <locale>
#include <unordered_set>
#include <cctype>

namespace {
// Закрываем и проверяем поток, чтобы не считать неудачную запись успешной.
void CommitFile(std::ofstream& ioStream, const std::string& iPath)
{
    ioStream.close();
    if (!ioStream) { throw std::runtime_error("Write failed: " + iPath); }
    std::filesystem::rename(iPath + ".tmp", iPath);
}
}

// Столбец описывает имя, тип и ограничения. PRIMARY KEY автоматически включает UNIQUE и NOT NULL.
Column::Column(const std::string& iName, const DataType iType, const bool iPrimary, const bool iUnique, const bool iNotNull) : _columnName(iName), _type(iType), _primary(iPrimary), _unique(iUnique || iPrimary), _notNull(iNotNull || iPrimary)
{
}

// Методы Get возвращают свойства столбца, а Set позволяют изменить их.
std::string Column::GetName() const
{
    return _columnName;
}

void Column::SetName(const std::string iNewName)
{
    _columnName = iNewName;
}

DataType Column::GetType() const
{
    return _type;
}

bool Column::IsPrimary() const
{
    return _primary;
}

bool Column::IsUnique() const
{
    return _unique;
}

bool Column::IsNotNull() const
{
    return _notNull;
}

// Пустая ячейка содержит std::monostate, то есть SQL NULL. Остальные конструкторы записывают значение своего типа.
Cell::Cell() = default;

Cell::Cell(const int iValue) : _value(iValue)
{
}

Cell::Cell(const double iValue) : _value(iValue)
{
}

Cell::Cell(const std::string& iValue) : _value(iValue)
{
}

Cell::Cell(const bool iValue) : _value(iValue)
{
}

// Определяем тип значения по активной альтернативе std::variant.
DataType Cell::GetType() const
{
    if (IsInt()) { return DataType::INT; }
    if (IsDouble()) { return DataType::DOUBLE; }
    if (IsString()) { return DataType::STRING; }
    if (IsBool()) { return DataType::BOOL; }
    return DataType::NONE;
}

// Методы Is проверяют тип, Get извлекают значение указанного типа из variant.
bool Cell::IsNull() const
{
    return std::holds_alternative<std::monostate>(_value);
}

bool Cell::IsInt() const
{
    return std::holds_alternative<int>(_value);
}

int Cell::GetInt() const
{
    return std::get<int>(_value);
}

bool Cell::IsDouble() const
{
    return std::holds_alternative<double>(_value);
}

double Cell::GetDouble() const
{
    return std::get<double>(_value);
}

bool Cell::IsString() const
{
    return std::holds_alternative<std::string>(_value);
}

const std::string& Cell::GetString() const
{
    return std::get<std::string>(_value);
}

bool Cell::IsBool() const
{
    return std::holds_alternative<bool>(_value);
}

bool Cell::GetBool() const
{
    return std::get<bool>(_value);
}

// Преобразование ячейки в текст для вывода и файлового хранения.
std::string Cell::ToString() const
{
    if (IsNull()) { return "NULL"; }
    if (IsInt()) { return std::to_string(GetInt()); }
    if (IsString()) { return GetString(); }
    if (IsBool()) { return GetBool() ? "true" : "false"; }
    std::ostringstream stream;
    stream.imbue(std::locale::classic());
    stream << std::setprecision(std::numeric_limits<double>::max_digits10) << GetDouble();
    return stream.str();
}

bool Cell::operator==(const Cell& iOther) const
{
    return !IsNull() && !iOther.IsNull() && _value == iOther._value;
}

bool Cell::operator!=(const Cell& iOther) const
{
    return !(*this == iOther);
}

// Сравнение через variant используется для сортировки; сравнение SQL с NULL отдельно обрабатывается исполнителем.
bool Cell::operator<(const Cell& iOther) const
{
    return _value < iOther._value;
}

bool Cell::operator>(const Cell& iOther) const
{
    return iOther < *this;
}

bool Cell::operator<=(const Cell& iOther) const
{
    return !(iOther < *this);
}

bool Cell::operator>=(const Cell& iOther) const
{
    return !(*this < iOther);
}

// Строка хранит последовательность ячеек в порядке столбцов таблицы.
void Row::AddCell(const Cell& iCell)
{
    _cells.push_back(iCell);
}

// at проверяет границы вектора; некорректный номер вызывает исключение.
void Row::SetCell(const int iIndex, const Cell& iCell)
{
    _cells.at(iIndex) = iCell;
}

const Cell& Row::GetCell(const int iIndex) const
{
    return _cells.at(iIndex);
}

int Row::GetCellCount() const
{
    return static_cast<int>(_cells.size());
}

// Удаление ячейки сдвигает следующие ячейки влево.
void Row::DropCell(const int iIndex)
{
    (void)_cells.at(iIndex);
    _cells.erase(_cells.begin() + iIndex);
}

// Таблица может быть временной или иметь пути к файлам схемы и данных.
Table::Table(const std::string& iName) : _tableName(iName)
{
}
// Таблица может быть временной или иметь пути к файлам схемы и данных.
Table::Table(const std::string& iName, const std::string& iStructurePath, const std::string& iDataPath) : _tableName(iName), _structureFilePath(iStructurePath), _dataFilePath(iDataPath)
{
}

std::string Table::GetName() const
{
    return _tableName;
}

void Table::SetName(const std::string iNewName)
{
    _tableName = iNewName;
}

// Изменение схемы делает прежние индексы неактуальными.
void Table::AddColumn(const Column& iColumn)
{
    _columns.push_back(iColumn);
    _indexesDirty = true;
    _rangeDirty = true;
}

Column& Table::GetColumn(const int iIndex)
{
    return _columns.at(iIndex);
}

int Table::GetColumnCount() const
{
    return static_cast<int>(_columns.size());
}

std::string Table::GetColumnName(const int iIndex) const
{
    return _columns.at(iIndex).GetName();
}

DataType Table::GetColumnType(const int iIndex) const
{
    return _columns.at(iIndex).GetType();
}

// Удаляем описание столбца и помечаем индексы для перестроения.
void Table::DropColumn(const int iIndex)
{
    (void)_columns.at(iIndex);
    _columns.erase(_columns.begin() + iIndex);
    _indexesDirty = true;
    _rangeDirty = true;
}

int Table::GetRowCount() const
{
    return static_cast<int>(_rows.size());
}

// Проверяем число ячеек и их типы на соответствие схеме; NULL проверяется отдельно.
ValidationResult Table::ValidateRow(const Row& iRow) const
{
    if (iRow.GetCellCount() != static_cast<int>(_columns.size())) {
        return ValidationResult::COUNT_MISMATCH;
    }

    for (size_t i = 0; i < _columns.size(); i++) {
        const Cell& cell = iRow.GetCell(i);

        if (cell.IsNull()) {
            continue;
        }

        if (cell.GetType() != _columns.at(i).GetType()) {
            return ValidationResult::TYPE_MISMATCH;
        }
    }

    return ValidationResult::OK;
}

// Преобразуем значение в ключ хеш-таблицы; +0 и -0 должны иметь одинаковый ключ.
std::string Table::MakeIndexKey(const Cell& iValue)
{
    if (iValue.IsDouble() && iValue.GetDouble() == 0.0) { return "0"; }
    return iValue.ToString();
}

// Проверяем корректность строки относительно схемы, включая NOT NULL.
void Table::CheckConstraints(const Row& iRow) const
{
    if (ValidateRow(iRow) != ValidationResult::OK) { throw std::runtime_error("Invalid row count or type"); }
    for (int i = 0; i < GetColumnCount(); ++i) {
        if (_columns[i].IsNotNull() && iRow.GetCell(i).IsNull()) {
            throw std::runtime_error("NOT NULL constraint: " + _columns[i].GetName());
        }
    }
}

// Ленивое построение хеш-индексов по уникальным столбцам: если индекс актуален, повторная работа не нужна.
void Table::RebuildIndexes() const
{
    if (!_indexesDirty) { return; }
    // Строим временную карту индексов: если найдётся нарушение UNIQUE, старый индекс не заменится.
    decltype(_indexes) indexes;
    for (int i = 0; i < GetColumnCount(); ++i) {
        if (_columns[i].IsUnique()) { indexes.try_emplace(i); }
    }
    for (int i = 0; i < GetRowCount(); ++i) {
        CheckConstraints(_rows[i]);
        for (auto& [column, index] : indexes) {
            const auto& cell = _rows[i].GetCell(column);
            if (!cell.IsNull() && !index.emplace(MakeIndexKey(cell), i).second) {
                throw std::runtime_error("UNIQUE constraint: " + _columns[column].GetName());
            }
        }
    }
    _indexes = std::move(indexes);
    _indexesDirty = false;
}

// Построение индекса также проверяет отсутствие повторяющихся уникальных ключей.
void Table::ValidateConstraints() const
{
    RebuildIndexes();
}

// Поиск по индексу: nullopt означает отсутствие подходящего индекса, пустой вектор — отсутствие совпадений.
std::optional<std::vector<int>> Table::FindIndexedRows(const int iColumn, const Cell& iValue) const
{
    if (iValue.IsNull() || iValue.GetType() != GetColumnType(iColumn)) { return std::nullopt; }
    if (!_columns.at(iColumn).IsUnique()) {
        if (_columns.at(iColumn).GetIndexName().empty()) { return std::nullopt; }
        RebuildRangeIndexes();
        return _rangeIndexes.at(iColumn)->FindEqual(iValue);
    }
    RebuildIndexes();
    const auto& index = _indexes.at(iColumn);
    const auto it = index.find(MakeIndexKey(iValue));
    if (it == index.end()) { return std::vector<int>{}; }
    return std::vector<int>{it->second};
}

// Перед добавлением строки проверяем ограничения, затем обновляем хеш-индекс и инвалидируем B+ дерево.
ValidationResult Table::InsertRow(const Row& iRow)
{
    const auto result = ValidateRow(iRow);
    if (result != ValidationResult::OK) { return result; }
    // Used by intermediate JOIN tables; no constraints on their schema.
    if (_indexesDirty) { RebuildIndexes(); }
    CheckConstraints(iRow);
    for (const auto& [column, index] : _indexes) {
        const auto& cell = iRow.GetCell(column);
        if (!cell.IsNull() && index.contains(MakeIndexKey(cell))) { throw std::runtime_error("UNIQUE constraint: " + _columns[column].GetName()); }
    }
    const int rowIndex = GetRowCount();
    _rows.push_back(iRow);
    _rangeDirty = true;
    for (auto& [column, index] : _indexes) {
        const auto& cell = iRow.GetCell(column);
        if (!cell.IsNull()) { index.emplace(MakeIndexKey(cell), rowIndex); }
    }
    return ValidationResult::OK;
}

// Проверяем всю пачку строк на ограничения до её вставки, включая повторы внутри пачки.
void Table::InsertRows(const std::vector<Row>& iRows)
{
    RebuildIndexes();
    // pending хранит ключи новых строк для обнаружения повторов внутри одной команды INSERT.
    std::unordered_map<int, std::unordered_set<std::string>> pending;
    for (const auto& row : iRows) {
        CheckConstraints(row);
        for (const auto& [column, index] : _indexes) {
            const auto& cell = row.GetCell(column);
            if (cell.IsNull()) { continue; }
            const auto key = MakeIndexKey(cell);
            if (index.contains(key) || !pending[column].insert(key).second) { throw std::runtime_error("UNIQUE constraint: " + _columns[column].GetName()); }
        }
    }
    for (const auto& row : iRows) { InsertRow(row); }
}

// Обновление данных: при изменении уникального ключа сначала проверяем копию таблицы, чтобы ошибочная команда не повредила данные.
void Table::UpdateRows(const std::vector<int>& iRows, const std::vector<std::pair<int, Cell>>& iChanges)
{
    if (iRows.empty()) { return; }
    _rangeDirty = true;
    bool indexed = false;
    for (const auto& [column, value] : iChanges) {
        const auto& definition = _columns.at(column);
        if (value.IsNull() && definition.IsNotNull()) { throw std::runtime_error("NOT NULL constraint: " + definition.GetName()); }
        if (!value.IsNull() && value.GetType() != definition.GetType()) { throw std::runtime_error("Update type mismatch"); }
        indexed |= definition.IsUnique();
    }
    // При обновлении уникального столбца необходимо перепроверить уникальность всех строк.
    if (indexed) {
        // Validate the final state before committing an indexed update.
        Table changed = *this;
        changed._indexesDirty = true;
        changed._rangeDirty = true;
        for (const int row : iRows) {
            for (const auto& [column, value] : iChanges) { changed._rows.at(row).SetCell(column, value); }
        }
        changed.RebuildIndexes();
        *this = std::move(changed);
    } else {
        for (const int row : iRows) {
            for (const auto& [column, value] : iChanges) { _rows.at(row).SetCell(column, value); }
        }
    }
}

// Возвращаем изменяемый указатель на строку. Изменения через указатель могут нарушить актуальность индексов.
Row* Table::GetRow(const int iRowIndex)
{
    if (iRowIndex >= 0 && iRowIndex < GetRowCount()) {
        _indexesDirty = true;
        _rangeDirty = true;
        return &_rows.at(iRowIndex);
    }

    return nullptr;
}

// Удаляем строки одним проходом с сохранением порядка оставшихся, затем перестраиваем индексы по необходимости.
void Table::DeleteRows(const std::vector<int>& iIndexes)
{
    // Сначала отмечаем удаляемые строки по их исходным номерам.
    std::vector<bool> removed(_rows.size(), false);
    for (const int index : iIndexes) { removed.at(index) = true; }
    // Перемещаем оставшиеся строки к началу вектора, не вызывая дорогостоящее erase для каждой строки.
    std::size_t writeIndex = 0;
    for (std::size_t readIndex = 0; readIndex < _rows.size(); ++readIndex) {
        if (!removed[readIndex]) {
            if (writeIndex != readIndex) { _rows[writeIndex] = std::move(_rows[readIndex]); }
            ++writeIndex;
        }
    }
    _rows.resize(writeIndex);
    _indexesDirty = true;
    _rangeDirty = true;
}

// TRUNCATE очищает значения, сохраняя схему таблицы.
void Table::ClearRows()
{
    _rows.clear();
    _indexesDirty = true;
    _rangeDirty = true;
}

// Возвращаем ссылку только для чтения: копировать всю таблицу не требуется.
const std::vector<Row>& Table::SelectAll() const
{
    return _rows;
}

// Настраиваем места хранения схемы и строк.
void Table::SetStructurePath(const std::string& iPath)
{
    _structureFilePath = iPath;
}

void Table::SetDataPath(const std::string& iPath)
{
    _dataFilePath = iPath;
}

// В текстовом файле схемы записываем имена, типы, ограничения и метаданные столбцов.
bool Table::SaveStructureToFile() const
{
    ValidateConstraints();
    std::ofstream fout(_structureFilePath + ".tmp");
    if (!fout) {
        std::cerr << "Failed to open structure file.\n";
        return false;
    }

    fout << _tableName << "\n";

    for (const auto& col : _columns) {
        fout << col.GetName() << " ";

        switch (col.GetType()) {
            case DataType::INT : fout << "INT"; break;
            case DataType::DOUBLE : fout << "DOUBLE"; break;
            case DataType::STRING : fout << "STRING"; break;
            case DataType::BOOL : fout << "BOOL"; break;
            default: throw std::runtime_error("Invalid column type");
        }

        if (col.IsPrimary()) { fout << " PRIMARY"; }
        else if (col.IsUnique()) { fout << " UNIQUE"; }
        if (col.IsNotNull() && !col.IsPrimary()) { fout << " NOTNULL"; }
        if (!col.GetReferenceTable().empty()) { fout << " REFERENCES " << col.GetReferenceTable() << " " << col.GetReferenceColumn(); }
        if (!col.GetIndexName().empty()) { fout << " INDEX " << col.GetIndexName(); }
        fout << "\n";
    }

    CommitFile(fout, _structureFilePath);
    return true;
}

// Восстанавливаем описание столбцов из текстового файла и проверяем его формат.
bool Table::LoadStructureFromFile()
{
    std::ifstream fin(_structureFilePath);

    if (!fin) {
        std::cerr << "Failed to open structure file.\n";
        return false;
    }

    std::string name;
    if (!std::getline(fin, name) || name != _tableName) { return false; }
    std::vector<Column> columns;
    std::unordered_set<std::string> names;
    std::string line;
    bool hasPrimary = false;
    while (std::getline(fin, line)) {
        std::istringstream input(line);
        std::string colName, typeStr, extra;
        if (!(input >> colName >> typeStr) || !names.insert(colName).second) { return false; }
        DataType type;
        if (typeStr == "INT") { type = DataType::INT; }
        else if (typeStr == "DOUBLE") { type = DataType::DOUBLE; }
        else if (typeStr == "STRING") { type = DataType::STRING; }
        else if (typeStr == "BOOL") { type = DataType::BOOL; }
        else { return false; }
        bool primary = false, unique = false, notNull = false;
        std::string refTable, refColumn, indexName;
        while (input >> extra) {
            if (extra == "PRIMARY" && !primary && !hasPrimary) { primary = true; hasPrimary = true; }
            else if (extra == "UNIQUE" && !unique) { unique = true; }
            else if (extra == "NOTNULL" && !notNull) { notNull = true; }
            else if (extra == "REFERENCES" && refTable.empty() && (input >> refTable >> refColumn)) {}
            else if (extra == "INDEX" && indexName.empty() && (input >> indexName)) {}
            else { return false; }
        }
        columns.emplace_back(colName, type, primary, unique, notNull);
        columns.back().SetReference(refTable, refColumn);
        columns.back().SetIndexName(indexName);
    }
    if (fin.bad() || columns.empty()) { return false; }
    _columns = std::move(columns);
    _indexesDirty = true;
    _rangeDirty = true;
    return true;
}

// Записываем строки в текстовом формате; кавычки позволяют отличить строку "NULL" от отсутствующего значения.
bool Table::SaveDataToFile() const
{
    std::ofstream fout(_dataFilePath + ".tmp", std::ios::binary);
    if (!fout) { return false; }
    for (const auto& row : _rows) {
        for (int i = 0; i < row.GetCellCount(); ++i) {
            if (i != 0) { fout << ','; }
            const Cell& cell = row.GetCell(i);
            if (cell.IsString()) {
                fout << '"';
                for (const char ch : cell.GetString()) {
                    if (ch == '"') { fout << '"'; }
                    fout << ch;
                }
                fout << '"';
            } else {
                fout << cell.ToString();
            }
        }
        fout << '\n';
    }
    CommitFile(fout, _dataFilePath);
    return true;
}

// Читаем поля, распознаём кавычки и NULL, преобразуем значения по типам схемы и проверяем ограничения.
bool Table::LoadDataFromFile()
{
    std::ifstream fin(_dataFilePath, std::ios::binary);
    if (!fin) { return false; }
    if (GetColumnCount() == 0) { return false; }
    std::vector<Row> loadedRows;
    while (fin.peek() != EOF) {
        Row row;
        for (int i = 0; i < GetColumnCount(); ++i) {
            const bool quoted = fin.peek() == '"';
            std::string value;
            if (quoted) {
                fin.get();
                bool closed = false;
                char ch;
                while (fin.get(ch)) {
                    if (ch == '"') {
                        if (fin.peek() == '"') { fin.get(); value += '"'; }
                        else { closed = true; break; }
                    } else { value += ch; }
                }
                if (!closed) { throw std::runtime_error("Unclosed CSV field: " + _dataFilePath); }
            } else {
                while (fin.peek() != EOF && fin.peek() != ',' && fin.peek() != '\n' && fin.peek() != '\r') {
                    value += static_cast<char>(fin.get());
                }
            }
            const auto type = GetColumnType(i);
            if (!quoted && value == "NULL") { row.AddCell(Cell()); }
            else if (quoted && type == DataType::STRING) { row.AddCell(Cell(value)); }
            else if (!quoted && type == DataType::INT) {
                std::size_t used = 0;
                const int number = std::stoi(value, &used);
                if (used != value.size()) { throw std::runtime_error("Invalid integer field"); }
                row.AddCell(Cell(number));
            } else if (!quoted && type == DataType::DOUBLE) {
                std::size_t used = 0;
                const double number = std::stod(value, &used);
                if (used != value.size() || !std::isfinite(number)) { throw std::runtime_error("Invalid double field"); }
                row.AddCell(Cell(number));
            } else if (!quoted && type == DataType::BOOL && (value == "true" || value == "false" || value == "1" || value == "0")) {
                row.AddCell(Cell(value == "true" || value == "1"));
            } else { throw std::runtime_error("Invalid field: " + _dataFilePath); }
            if (i + 1 < GetColumnCount() && fin.get() != ',') { throw std::runtime_error("Missing CSV field"); }
        }
        if (fin.peek() == '\r') { fin.get(); }
        if (fin.peek() != EOF && fin.get() != '\n') { throw std::runtime_error("Extra CSV field"); }
        if (ValidateRow(row) != ValidationResult::OK) { throw std::runtime_error("Invalid row"); }
        loadedRows.push_back(std::move(row));
    }
    if (fin.bad()) { throw std::runtime_error("Read failed: " + _dataFilePath); }
    _rows = std::move(loadedRows);
    _indexesDirty = true;
    _rangeDirty = true;
    RebuildIndexes();
    return true;
}

// Конструкторы базы создают объект с именем и каталогом хранения.
Database::Database() : _databaseName(""), _databaseFolderPath("")
{
}

Database::Database(const std::string& iName, const std::string& iFolderPath) : _databaseName(iName), _databaseFolderPath(iFolderPath)
{
    std::filesystem::create_directories(_databaseFolderPath + "/tables");
    std::filesystem::create_directories(_databaseFolderPath + "/data");
}

std::string Database::GetName() const
{
    return _databaseName;
}

// Ищем таблицу по имени. Если её нет, возвращаем nullptr.
Table* Database::GetTable(const std::string& iTableName)
{
    for (Table& table : _tables) {
        if (table.GetName() == iTableName) {
            return &table;
        }
    }
    return nullptr;
}

// Создаём таблицу с собственными путями к файлам; дублирующееся имя не допускается.
bool Database::CreateTable(const std::string& iTableName)
{
    if (GetTable(iTableName) != nullptr) {
        return false;
    }

    std::string structurePath = _databaseFolderPath + "/tables/" + iTableName + ".tbl";
    std::string dataPath = _databaseFolderPath + "/data/" + iTableName + ".dat";

    if (!std::filesystem::exists(_databaseFolderPath + "/database.sdb") && (std::filesystem::exists(structurePath) || std::filesystem::exists(dataPath))) {
        return false;
    }

    _tables.emplace_back(Table(iTableName, structurePath, dataPath));

    return true;
}

// Удаляем таблицу из памяти и её файлы на диске.
void Database::DropTable(const std::string& iTableName)
{
    for (size_t i = 0; i < _tables.size(); i++) {
        if (_tables.at(i).GetName() == iTableName) {

            std::string structurePath = _databaseFolderPath + "/tables/" + iTableName + ".tbl";
            std::string dataPath = _databaseFolderPath + "/data/" + iTableName + ".dat";

            _tables.erase(_tables.begin() + i);
            SaveDatabase();
            std::filesystem::remove(structurePath);
            std::filesystem::remove(dataPath);

            std::cout << "Table dropped: " << iTableName << "\n";
            return;
        }
    }

    throw std::runtime_error("Table not found: " + iTableName);
}

// Собираем имена таблиц для SHOW TABLES.
std::vector<std::string> Database::ListTables() const
{
    std::vector<std::string> names;

    for (size_t i = 0; i < _tables.size(); i++) {
        names.push_back(_tables.at(i).GetName());
    }

    return names;
}

// Текстовое сохранение: отдельно записываем метаданные базы, схемы и данные таблиц.
void Database::SaveDatabase() const
{
    ValidateReferences();
    if (std::filesystem::exists(_databaseFolderPath + "/database.sdb")) { BinaryStorage::Save(*this); return; }
    std::string registryPath = _databaseFolderPath + "/tables.meta";
    std::ofstream fout(registryPath + ".tmp");

    if (!fout) {
        throw std::runtime_error("Failed to save tables registry");
    }

    for (size_t i = 0; i < _tables.size(); i++) {
        fout << _tables.at(i).GetName() << "\n";

        if (!_tables.at(i).SaveStructureToFile() || !_tables.at(i).SaveDataToFile()) {
            throw std::runtime_error("Failed to save table " + _tables.at(i).GetName());
        }
    }

    CommitFile(fout, registryPath);
    std::cout << "Database saved.\n";
}

// Восстанавливаем базу из двоичного снимка, если он имеется, иначе читаем текстовые файлы.
void Database::LoadDatabase()
{
    // Двоичный снимок имеет приоритет перед текстовым представлением.
    if (std::filesystem::exists(_databaseFolderPath + "/database.sdb")) { BinaryStorage::Load(*this); return; }
    std::vector<Table> loadedTables;

    std::string registryPath = _databaseFolderPath + "/tables.meta";

    if (!std::filesystem::exists(registryPath)) {
        _tables.clear();
        return;
    }

    std::ifstream fin(registryPath);
    if (!fin) {
        throw std::runtime_error("Failed to open table registry");
    }

    std::string tableName;
    std::unordered_set<std::string> names;

    while (std::getline(fin, tableName)) {
        if (tableName.empty()) {
            continue;
        }

        if (!std::all_of(tableName.begin(), tableName.end(), [](const unsigned char iCh) { return std::isalnum(iCh) || iCh == '_'; }) || !names.insert(tableName).second) {
            throw std::runtime_error("Invalid table registry entry");
        }
        std::string structurePath = _databaseFolderPath + "/tables/" + tableName + ".tbl";
        std::string dataPath = _databaseFolderPath + "/data/" + tableName + ".dat";

        Table table(tableName, structurePath, dataPath);

        if (!table.LoadStructureFromFile() || !table.LoadDataFromFile()) {
            throw std::runtime_error("Failed to load table " + tableName);
        }
        loadedTables.push_back(std::move(table));
    }

    if (fin.bad()) { throw std::runtime_error("Failed to read table registry"); }
    // Проверяем ссылочную целостность восстановленного состояния до замены текущих таблиц.
    Database candidate = *this;
    candidate._tables = std::move(loadedTables);
    candidate.ValidateReferences();
    _tables = std::move(candidate._tables);
    std::cout << "Database loaded.\n";

    fin.close();
}

// Храним имя таблицы и столбца, на которые указывает внешний ключ.
void Column::SetReference(const std::string& iTable, const std::string& iColumn)
{
    _referenceTable = iTable;
    _referenceColumn = iColumn;
}
const std::string& Column::GetReferenceTable() const { return _referenceTable; }
const std::string& Column::GetReferenceColumn() const { return _referenceColumn; }
void Column::SetIndexName(const std::string& iName) { _indexName = iName; }
const std::string& Column::GetIndexName() const { return _indexName; }
const Column& Table::GetColumn(const int iIndex) const { return _columns.at(iIndex); }

// Записываем имя явного индекса в метаданные столбца и отмечаем необходимость построения дерева.
void Table::CreateIndex(const int iColumn, const std::string& iName)
{
    if (!_columns.at(iColumn).GetIndexName().empty()) { throw std::runtime_error("Column already indexed"); }
    _columns.at(iColumn).SetIndexName(iName);
    _rangeDirty = true;
}
// Удаляем определение индекса; дерево перестроится при следующем обращении.
void Table::DropIndex(const int iColumn)
{
    _columns.at(iColumn).SetIndexName("");
    _rangeDirty = true;
}
// Лениво создаём B+ деревья для явно индексированных столбцов; NULL не участвует в индексном поиске.
void Table::RebuildRangeIndexes() const
{
    if (!_rangeDirty) { return; }
    decltype(_rangeIndexes) indexes;
    for (int i = 0; i < GetColumnCount(); ++i) {
        if (_columns[i].GetIndexName().empty()) { continue; }
        std::vector<std::pair<Cell, int>> entries;
        entries.reserve(_rows.size());
        for (int j = 0; j < GetRowCount(); ++j) {
            const auto& cell = _rows[j].GetCell(i);
            if (!cell.IsNull()) { entries.emplace_back(cell, j); }
        }
        indexes.emplace(i, std::make_shared<BPlusTree>(std::move(entries)));
    }
    _rangeIndexes = std::move(indexes);
    _rangeDirty = false;
}
// Передаём условие диапазона дереву: направление и включение граничного значения задаются аргументами.
std::optional<std::vector<int>> Table::FindRange(const int iColumn, const Cell& iValue, const bool iLower, const bool iInclusive) const
{
    if (_columns.at(iColumn).GetIndexName().empty() || iValue.IsNull() || iValue.GetType() != GetColumnType(iColumn)) { return std::nullopt; }
    RebuildRangeIndexes();
    return _rangeIndexes.at(iColumn)->FindRange(iValue, iLower, iInclusive);
}

// Проверяем, имеются ли внешние ключи в таблицах базы.
bool Database::HasReferences() const
{
    for (const auto& table : _tables) {
        for (int i = 0; i < table.GetColumnCount(); ++i) {
            if (!table.GetColumn(i).GetReferenceTable().empty()) { return true; }
        }
    }
    return false;
}
// Проверяем ссылочную целостность: значение внешнего ключа должно существовать в целевом столбце, NULL допустим.
void Database::ValidateReferences() const
{
    for (const auto& table : _tables) {
        for (int i = 0; i < table.GetColumnCount(); ++i) {
            const auto& col = table.GetColumn(i);
            if (col.GetReferenceTable().empty()) { continue; }
            const auto parent = std::find_if(_tables.begin(), _tables.end(), [&](const Table& iTable) { return iTable.GetName() == col.GetReferenceTable(); });
            if (parent == _tables.end()) { throw std::runtime_error("FOREIGN KEY: referenced table missing"); }
            int target = -1;
            for (int j = 0; j < parent->GetColumnCount(); ++j) { if (parent->GetColumnName(j) == col.GetReferenceColumn()) { target = j; break; } }
            if (target < 0 || !parent->GetColumn(target).IsUnique() || parent->GetColumnType(target) != col.GetType()) { throw std::runtime_error("FOREIGN KEY: target must be a compatible unique column"); }
            for (const auto& row : table.SelectAll()) {
                const auto& cell = row.GetCell(i);
                if (!cell.IsNull() && parent->FindIndexedRows(target, cell).value().empty()) { throw std::runtime_error("FOREIGN KEY constraint: " + table.GetName() + "." + col.GetName()); }
            }
        }
    }
}
// Имя индекса должно быть уникальным в пределах базы, а столбец существовать.
void Database::CreateIndex(const std::string& iName, const std::string& iTable, const std::string& iColumn)
{
    for (const auto& table : _tables) { for (int i = 0; i < table.GetColumnCount(); ++i) { if (table.GetColumn(i).GetIndexName() == iName) { throw std::runtime_error("Index already exists"); } } }
    auto* pTable = GetTable(iTable);
    if (pTable) { for (int i = 0; i < pTable->GetColumnCount(); ++i) { if (pTable->GetColumnName(i) == iColumn) { pTable->CreateIndex(i, iName); return; } } }
    throw std::runtime_error("Index target not found");
}
// Находим индекс по имени среди таблиц и удаляем его определение.
void Database::DropIndex(const std::string& iName)
{
    for (auto& table : _tables) { for (int i = 0; i < table.GetColumnCount(); ++i) { if (table.GetColumn(i).GetIndexName() == iName) { table.DropIndex(i); return; } } }
    throw std::runtime_error("Index not found");
}
