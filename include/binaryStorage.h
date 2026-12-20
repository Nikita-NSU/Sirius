#pragma once

class Database;

class BinaryStorage
{
public:
    static void Save(const Database& iDatabase);
    static void Load(Database& ioDatabase);
};
