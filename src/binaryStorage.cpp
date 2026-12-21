// Запись и чтение двоичного снимка базы database.sdb. Сохраняет схему, ограничения, определения индексов и значения ячеек.
#include "binaryStorage.h"
#include "core.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <unordered_set>
#ifdef __linux__
#include <fcntl.h>
#include <unistd.h>
#endif

namespace {
// Лимиты ограничивают размеры, читаемые из потенциально повреждённого файла.
constexpr std::uint32_t MAX_STRING = 16 * 1024 * 1024;
constexpr std::uint32_t MAX_COLUMNS = 10000;
constexpr std::uint32_t MAX_TABLES = 10000;
constexpr std::uint32_t MAX_ROWS = 100000000;
// Сигнатура идентифицирует формат двоичного снимка. Она остаётся SIRIUS13 для совместимости.
constexpr char MAGIC[] = "SIRIUS13";
// Записывает младший байт первым (little-endian), независимо от порядка байтов процессора.
void WriteNumber(std::ostream& ioStream, std::uint64_t iNumber, const unsigned iBytes)
{
    for (unsigned i = 0; i < iBytes; ++i) { ioStream.put(static_cast<char>(iNumber & 255)); iNumber >>= 8; }
    if (!ioStream) { throw std::runtime_error("Binary write failed"); }
}
// Восстанавливает число из заданного количества байтов; EOF до завершения означает повреждённый файл.
std::uint64_t ReadNumber(std::istream& ioStream, const unsigned iBytes)
{
    std::uint64_t value = 0;
    for (unsigned i = 0; i < iBytes; ++i) {
        const int ch = ioStream.get();
        if (ch == EOF) { throw std::runtime_error("Truncated binary database"); }
        value |= static_cast<std::uint64_t>(ch) << (8 * i);
    }
    return value;
}
// Записывает длину строки в 4 байтах, затем её содержимое без завершающего нуля.
void WriteString(std::ostream& ioStream, const std::string& iValue)
{
    if (iValue.size() > MAX_STRING) { throw std::runtime_error("Binary string too long"); }
    WriteNumber(ioStream, iValue.size(), 4);
    ioStream.write(iValue.data(), static_cast<std::streamsize>(iValue.size()));
    if (!ioStream) { throw std::runtime_error("Binary write failed"); }
}
// Сначала читает и проверяет длину, затем ровно столько байтов строки.
std::string ReadString(std::istream& ioStream)
{
    const auto length = ReadNumber(ioStream, 4);
    if (length > MAX_STRING) { throw std::runtime_error("Invalid binary string length"); }
    std::string value(length, '\0');
    if (!ioStream.read(value.data(), static_cast<std::streamsize>(length))) { throw std::runtime_error("Truncated binary string"); }
    return value;
}
// Допустимые имена состоят из латинских букв, цифр и подчёркиваний; пустые имена запрещены.
bool ValidName(const std::string& iName)
{
    if (iName.empty()) { return false; }
    for (const unsigned char ch : iName) { if (!((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_')) { return false; } }
    return true;
}
// Сначала записывает тег типа, затем двоичное значение. bit_cast сохраняет битовое представление числа.
void WriteCell(std::ostream& ioStream, const Cell& iCell)
{
    WriteNumber(ioStream, static_cast<unsigned>(iCell.GetType()), 1);
    if (iCell.IsInt()) { WriteNumber(ioStream, std::bit_cast<std::uint32_t>(static_cast<std::int32_t>(iCell.GetInt())), 4); }
    else if (iCell.IsDouble()) { WriteNumber(ioStream, std::bit_cast<std::uint64_t>(iCell.GetDouble()), 8); }
    else if (iCell.IsString()) { WriteString(ioStream, iCell.GetString()); }
    else if (iCell.IsBool()) { WriteNumber(ioStream, iCell.GetBool(), 1); }
}
// По тегу определяет, сколько байтов прочитать и какой конструктор Cell вызвать.
Cell ReadCell(std::istream& ioStream)
{
    switch (ReadNumber(ioStream, 1)) {
        case static_cast<unsigned>(DataType::NONE): return Cell();
        case static_cast<unsigned>(DataType::INT): return Cell(static_cast<int>(std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(ReadNumber(ioStream, 4)))));
        case static_cast<unsigned>(DataType::DOUBLE): {
            const double value = std::bit_cast<double>(ReadNumber(ioStream, 8));
            if (!std::isfinite(value)) { throw std::runtime_error("Invalid binary double"); }
            return Cell(value);
        }
        case static_cast<unsigned>(DataType::STRING): return Cell(ReadString(ioStream));
        case static_cast<unsigned>(DataType::BOOL): {
            const auto value = ReadNumber(ioStream, 1);
            if (value > 1) { throw std::runtime_error("Invalid binary boolean"); }
            return Cell(value == 1);
        }
        default: throw std::runtime_error("Invalid binary cell tag");
    }
}
}
// Сохраняет полный снимок активной базы: сначала во временный файл, затем заменяет прежний.
void BinaryStorage::Save(const Database& iDatabase)
{
    // Перед записью проверяем, что внешние ключи указывают на существующие значения.
    iDatabase.ValidateReferences();
    const auto path = iDatabase._databaseFolderPath + "/database.sdb";
    const auto temporary = path + ".tmp";
    try {
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        if (!file) { throw std::runtime_error("Cannot open binary database"); }
        // Формат файла начинается с сигнатуры и количества таблиц.
        file.write(MAGIC, sizeof(MAGIC) - 1);
        if (iDatabase._tables.size() > MAX_TABLES) { throw std::runtime_error("Too many tables"); }
        WriteNumber(file, iDatabase._tables.size(), 4);
        for (const auto& table : iDatabase._tables) {
            table.ValidateConstraints();
            WriteString(file, table.GetName());
            if (table.GetColumnCount() <= 0 || static_cast<unsigned>(table.GetColumnCount()) > MAX_COLUMNS || static_cast<unsigned>(table.GetRowCount()) > MAX_ROWS) { throw std::runtime_error("Binary database size limit"); }
            WriteNumber(file, table.GetColumnCount(), 4);
            // Для каждого столбца пишем название, тип, битовые флаги ограничений, внешнюю ссылку и имя индекса.
            for (int i = 0; i < table.GetColumnCount(); ++i) {
                const auto& col = table.GetColumn(i);
                WriteString(file, col.GetName());
                WriteNumber(file, static_cast<unsigned>(col.GetType()), 1);
                // Три ограничения кодируются битами 1, 2 и 4 в одном байте.
                WriteNumber(file, col.IsPrimary() | (col.IsUnique() << 1) | (col.IsNotNull() << 2), 1);
                WriteString(file, col.GetReferenceTable()); WriteString(file, col.GetReferenceColumn()); WriteString(file, col.GetIndexName());
            }
            // Далее пишем количество строк, затем все ячейки в порядке столбцов.
            WriteNumber(file, table.GetRowCount(), 4);
            for (const auto& row : table.SelectAll()) { for (int i = 0; i < row.GetCellCount(); ++i) { WriteCell(file, row.GetCell(i)); } }
        }
        file.close();
        if (!file) { throw std::runtime_error("Binary write failed"); }
#ifdef __linux__
        // Linux: fsync временного файла перед заменой для уменьшения риска потери данных при сбое питания.
        const int fileDescriptor = ::open(temporary.c_str(), O_RDONLY | O_CLOEXEC);
        if (fileDescriptor < 0) { throw std::runtime_error("Cannot open snapshot for fsync"); }
        const int syncResult = ::fsync(fileDescriptor);
        ::close(fileDescriptor);
        if (syncResult != 0) { throw std::runtime_error("Snapshot fsync failed"); }
#endif
        // Переименование заменяет старый снимок целиком; отдельного журнала WAL нет.
        std::filesystem::rename(temporary, path);
#ifdef __linux__
        // После замены пытаемся синхронизировать каталог; при неудаче выводим предупреждение.
        const int directoryDescriptor = ::open(iDatabase._databaseFolderPath.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (directoryDescriptor < 0) { std::cerr << "Warning: snapshot replaced, directory sync unavailable\n"; }
        else {
            if (::fsync(directoryDescriptor) != 0) { std::cerr << "Warning: snapshot replaced, directory sync failed\n"; }
            ::close(directoryDescriptor);
        }
#endif
    // При ошибке до завершения записи пытаемся убрать временный файл и повторно бросаем исключение.
    } catch (...) {
        std::error_code error;
        std::filesystem::remove(temporary, error);
        throw;
    }
    std::cout << "Database saved (binary).\n";
}
// Загружает снимок с проверкой сигнатуры, размеров, схем и целостности ссылок.
void BinaryStorage::Load(Database& ioDatabase)
{
    std::ifstream file(ioDatabase._databaseFolderPath + "/database.sdb", std::ios::binary);
    std::string magic(sizeof(MAGIC) - 1, '\0');
    if (!file.read(magic.data(), magic.size()) || magic != MAGIC) { throw std::runtime_error("Invalid binary database signature"); }
    const auto count = ReadNumber(file, 4);
    if (count > MAX_TABLES) { throw std::runtime_error("Too many binary tables"); }
    // Новые таблицы собираются отдельно, чтобы не заменять активные данные при ошибке чтения.
    std::vector<Table> tables;
    std::unordered_set<std::string> names, indexes;
    for (std::uint64_t i = 0; i < count; ++i) {
        const auto name = ReadString(file);
        if (!ValidName(name) || !names.insert(name).second) { throw std::runtime_error("Invalid table name"); }
        Table table(name, ioDatabase._databaseFolderPath + "/tables/" + name + ".tbl", ioDatabase._databaseFolderPath + "/data/" + name + ".dat");
        // Восстанавливаем схему таблицы и проверяем имена, типы, флаги и уникальность индексов.
        const auto columns = ReadNumber(file, 4);
        if (!columns || columns > MAX_COLUMNS) { throw std::runtime_error("Invalid binary column count"); }
        std::unordered_set<std::string> colNames;
        bool primary = false;
        for (std::uint64_t j = 0; j < columns; ++j) {
            const auto colName = ReadString(file);
            const auto type = ReadNumber(file, 1), flags = ReadNumber(file, 1);
            if (!ValidName(colName) || !colNames.insert(colName).second || type < 1 || type > 4 || flags > 7 || ((flags & 1) && primary)) { throw std::runtime_error("Invalid binary column definition"); }
            primary |= (flags & 1) != 0;
            Column col(colName, static_cast<DataType>(type), flags & 1, flags & 2, flags & 4);
            const auto refTable = ReadString(file), refColumn = ReadString(file), index = ReadString(file);
            if (refTable.empty() != refColumn.empty() || (!refTable.empty() && (!ValidName(refTable) || !ValidName(refColumn))) || (!index.empty() && (!ValidName(index) || !indexes.insert(index).second))) { throw std::runtime_error("Invalid binary metadata"); }
            col.SetReference(refTable, refColumn); col.SetIndexName(index); table.AddColumn(col);
        }
        // Затем читаем строки; InsertRow дополнительно проверяет типы и ограничения.
        const auto rows = ReadNumber(file, 4);
        if (rows > MAX_ROWS) { throw std::runtime_error("Too many binary rows"); }
        for (std::uint64_t j = 0; j < rows; ++j) {
            Row row;
            for (std::uint64_t k = 0; k < columns; ++k) { row.AddCell(ReadCell(file)); }
            if (table.InsertRow(row) != ValidationResult::OK) { throw std::runtime_error("Invalid binary row"); }
        }
        tables.push_back(std::move(table));
    }
    // Неожиданные лишние байты или ошибка потока считаются неверным форматом.
    if (file.peek() != EOF || file.bad()) { throw std::runtime_error("Trailing binary data or read failure"); }
    // Итоговую ссылочную целостность проверяем до подмены таблиц активной базы.
    Database candidate = ioDatabase;
    candidate._tables = std::move(tables);
    candidate.ValidateReferences();
    ioDatabase._tables = std::move(candidate._tables);
    std::cout << "Database loaded (binary).\n";
}
