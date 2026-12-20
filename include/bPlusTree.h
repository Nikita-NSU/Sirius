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
    struct Node
    {
        std::vector<Cell> keys;
        std::vector<int> rows;
        std::vector<std::shared_ptr<Node>> children;
        const Node* pNext = nullptr;
    };
    const Node* FindLeaf(const Cell& iValue) const;
    static constexpr std::size_t FANOUT = 32;
    std::shared_ptr<Node> _pRoot;
    std::shared_ptr<Node> _pFirst;
};
