// Интерфейс двоичного хранения. Save записывает всю базу, Load восстанавливает её после проверки формата.
#pragma once

class Database;

class BinaryStorage
{
public:
    static void Save(const Database& iDatabase);
    static void Load(Database& ioDatabase);
};
