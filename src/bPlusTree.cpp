// B+ дерево в оперативной памяти. Строится из отсортированных пар «значение — номер строки» и обслуживает поиск равенств и диапазонов.
#include "bPlusTree.h"

#include <algorithm>

// Построение дерева снизу вверх: сначала листья, затем внутренние уровни. Сортировка занимает O(n log n).
BPlusTree::BPlusTree(std::vector<std::pair<Cell, int>> iEntries)
{
    // Равные ключи сохраняют относительный порядок; это важно для повторяющихся значений.
    std::stable_sort(iEntries.begin(), iEntries.end(), [](const auto& iA, const auto& iB) { return iA.first < iB.first; });
    // Каждый элемент уровня содержит минимальный ключ поддерева и владеющий указатель на его корень.
    using LevelEntry = std::pair<Cell, std::shared_ptr<Node>>;
    std::vector<LevelEntry> level;
    std::shared_ptr<Node> pPrevious;
    // Разбиваем отсортированные записи на блоки по 32 элемента и создаём листья.
    for (std::size_t i = 0; i < iEntries.size(); i += FANOUT) {
        auto pLeaf = std::make_shared<Node>();
        for (std::size_t j = i; j < std::min(i + FANOUT, iEntries.size()); ++j) {
            pLeaf->keys.push_back(iEntries[j].first);
            pLeaf->rows.push_back(iEntries[j].second);
        }
        // Связываем листья в цепочку для диапазонного поиска без повторного спуска из корня.
        if (pPrevious) { pPrevious->pNext = pLeaf.get(); } else { _pFirst = pLeaf; }
        pPrevious = pLeaf;
        level.emplace_back(pLeaf->keys.front(), pLeaf);
    }
    // Пока на уровне более одного узла, собираем следующий уровень из групп потомков.
    while (level.size() > 1) {
        std::vector<LevelEntry> next;
        for (std::size_t i = 0; i < level.size(); i += FANOUT) {
            auto pParent = std::make_shared<Node>();
            for (std::size_t j = i; j < std::min(i + FANOUT, level.size()); ++j) {
                pParent->children.push_back(level[j].second);
                // Разделители — минимальные ключи всех потомков кроме первого.
                if (j != i) { pParent->keys.push_back(level[j].first); }
            }
            next.emplace_back(level[i].first, pParent);
        }
        level = std::move(next);
    }
    // У непустого дерева остаётся единственный узел — корень; пустое дерево без корня.
    if (!level.empty()) { _pRoot = level.front().second; }
}

// Спускается по разделителям от корня до подходящего листа; примерно O(log n).
const BPlusTree::Node* BPlusTree::FindLeaf(const Cell& iValue) const
{
    const Node* pNode = _pRoot.get();
    while (pNode && !pNode->children.empty()) {
        // lower_bound descends left of equal separators, preserving duplicates across leaves.
        // lower_bound выбирает левую ветвь при равенстве, чтобы не потерять дубликаты в соседних листьях.
        const auto index = std::lower_bound(pNode->keys.begin(), pNode->keys.end(), iValue) - pNode->keys.begin();
        pNode = pNode->children[index].get();
    }
    return pNode;
}

// Поиск равенства: идём по листьям до первого ключа больше искомого, собирая номера строк.
std::vector<int> BPlusTree::FindEqual(const Cell& iValue) const
{
    std::vector<int> result;
    for (auto pNode = FindLeaf(iValue); pNode; pNode = pNode->pNext) {
        for (std::size_t i = 0; i < pNode->keys.size(); ++i) {
            if (iValue < pNode->keys[i]) { std::sort(result.begin(), result.end()); return result; }
            if (!(pNode->keys[i] < iValue)) { result.push_back(pNode->rows[i]); }
        }
    }
    // Возвращаем номера в порядке исходной таблицы, а не в порядке ключей.
    std::sort(result.begin(), result.end());
    return result;
}

// Поиск диапазона: iLower задаёт нижнюю (>, >=) или верхнюю (<, <=) границу, iInclusive — включение границы.
std::vector<int> BPlusTree::FindRange(const Cell& iValue, const bool iLower, const bool iInclusive) const
{
    std::vector<int> result;
    // При нижней границе начинаем с найденного листа, при верхней — с первого листа.
    for (auto pNode = iLower ? FindLeaf(iValue) : _pFirst.get(); pNode; pNode = pNode->pNext) {
        for (std::size_t i = 0; i < pNode->keys.size(); ++i) {
            const auto& key = pNode->keys[i];
            // Проверяем отношение ключа к границе через оператор <, учитывая включительность.
            const bool match = iLower ? (iInclusive ? !(key < iValue) : iValue < key) : (iInclusive ? !(iValue < key) : key < iValue);
            if (match) { result.push_back(pNode->rows[i]); }
            else if (!iLower) { std::sort(result.begin(), result.end()); return result; }
        }
    }
    // Возвращаем номера в порядке исходной таблицы, а не в порядке ключей.
    std::sort(result.begin(), result.end());
    return result;
}
