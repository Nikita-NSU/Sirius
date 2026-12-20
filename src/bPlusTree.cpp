#include "bPlusTree.h"

#include <algorithm>

BPlusTree::BPlusTree(std::vector<std::pair<Cell, int>> iEntries)
{
    std::stable_sort(iEntries.begin(), iEntries.end(), [](const auto& iA, const auto& iB) { return iA.first < iB.first; });
    using LevelEntry = std::pair<Cell, std::shared_ptr<Node>>;
    std::vector<LevelEntry> level;
    std::shared_ptr<Node> pPrevious;
    for (std::size_t i = 0; i < iEntries.size(); i += FANOUT) {
        auto pLeaf = std::make_shared<Node>();
        for (std::size_t j = i; j < std::min(i + FANOUT, iEntries.size()); ++j) {
            pLeaf->keys.push_back(iEntries[j].first);
            pLeaf->rows.push_back(iEntries[j].second);
        }
        if (pPrevious) { pPrevious->pNext = pLeaf.get(); } else { _pFirst = pLeaf; }
        pPrevious = pLeaf;
        level.emplace_back(pLeaf->keys.front(), pLeaf);
    }
    while (level.size() > 1) {
        std::vector<LevelEntry> next;
        for (std::size_t i = 0; i < level.size(); i += FANOUT) {
            auto pParent = std::make_shared<Node>();
            for (std::size_t j = i; j < std::min(i + FANOUT, level.size()); ++j) {
                pParent->children.push_back(level[j].second);
                if (j != i) { pParent->keys.push_back(level[j].first); }
            }
            next.emplace_back(level[i].first, pParent);
        }
        level = std::move(next);
    }
    if (!level.empty()) { _pRoot = level.front().second; }
}

const BPlusTree::Node* BPlusTree::FindLeaf(const Cell& iValue) const
{
    const Node* pNode = _pRoot.get();
    while (pNode && !pNode->children.empty()) {
        // lower_bound descends left of equal separators, preserving duplicates across leaves.
        const auto index = std::lower_bound(pNode->keys.begin(), pNode->keys.end(), iValue) - pNode->keys.begin();
        pNode = pNode->children[index].get();
    }
    return pNode;
}

std::vector<int> BPlusTree::FindEqual(const Cell& iValue) const
{
    std::vector<int> result;
    for (auto pNode = FindLeaf(iValue); pNode; pNode = pNode->pNext) {
        for (std::size_t i = 0; i < pNode->keys.size(); ++i) {
            if (iValue < pNode->keys[i]) { std::sort(result.begin(), result.end()); return result; }
            if (!(pNode->keys[i] < iValue)) { result.push_back(pNode->rows[i]); }
        }
    }
    std::sort(result.begin(), result.end());
    return result;
}

std::vector<int> BPlusTree::FindRange(const Cell& iValue, const bool iLower, const bool iInclusive) const
{
    std::vector<int> result;
    for (auto pNode = iLower ? FindLeaf(iValue) : _pFirst.get(); pNode; pNode = pNode->pNext) {
        for (std::size_t i = 0; i < pNode->keys.size(); ++i) {
            const auto& key = pNode->keys[i];
            const bool match = iLower ? (iInclusive ? !(key < iValue) : iValue < key) : (iInclusive ? !(iValue < key) : key < iValue);
            if (match) { result.push_back(pNode->rows[i]); }
            else if (!iLower) { std::sort(result.begin(), result.end()); return result; }
        }
    }
    std::sort(result.begin(), result.end());
    return result;
}
