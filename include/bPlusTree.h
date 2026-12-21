// Интерфейс неизменяемого B+ дерева. Внутренние узлы направляют поиск, листья содержат номера строк и связи друг с другом.
#pragma once

#include "core.h"
#include <memory>
#include <vector>

// Immutable, bulk-loaded B+ tree. All row identifiers are kept in leaves.
class BPlusTree
{
public:
    explicit BPlusTree(std::vector<std::pair<Cell, int>> iEntries);
    std::vector<int> FindEqual(const Cell& iValue) const;
    std::vector<int> FindRange(const Cell& iValue, const bool iLower, const bool iInclusive) const;

private:
    // Один узел: листья хранят ключи и номера строк, внутренние узлы — ключи и указатели на потомков.
    struct Node
    {
        std::vector<Cell> keys;
        std::vector<int> rows;
        std::vector<std::shared_ptr<Node>> children;
        // Ссылка на соседний лист позволяет последовательно читать диапазон ключей.
        const Node* pNext = nullptr;
    };
    // Поиск первого подходящего листа от корня.
    const Node* FindLeaf(const Cell& iValue) const;
    // Максимальное ветвление дерева, определённое при компиляции.
    static constexpr std::size_t FANOUT = 32;
    // Владение корнем; _pFirst позволяет начать обход с первого листа.
    std::shared_ptr<Node> _pRoot;
    std::shared_ptr<Node> _pFirst;
};
