// Общие функции, используемые Parser и QueryExecutor. Здесь только объявления, реализация в helper.cpp.
#pragma once

#include "core.h"
#include "tokenizer.h"

std::string ConvertTokenTypeToString(const TokenType iType);

void PrintBorder(const std::vector<int>& iWidths, const std::vector<int>& iColumnIndexes);

bool EvaluateCondition(const Cell& iLeft, const TokenType iOp, const Cell& iRight);

std::vector<int> GetMatchingRows(const Table* ipTable, const int iColIndex, const TokenType iOp, const Cell& iCompVal);

int GetColumnIndex(const Table* ipTable, const std::string& iColumnName);

void CheckNotNull(const void* ipTable, const std::string& iTableName);

bool CheckOperator(const TokenType iOperatorType);
std::vector<int> GetAllRowIndexes(const Table* ipTable);
bool MatchLike(const std::string& iText, const std::string& iPattern);

std::vector<int> ComputeColumnWidths(const Table* ipTable, const std::vector<int>& iColIndexes, const std::vector<std::string>& iAliasNames = {});

void RemoveDuplicateRows(const Table* ipTable, const std::vector<int>& iColumnIndexes, std::vector<int>& ioRowIndexes);

void PrintTableResult(const Table* ipTable, const std::vector<int>& iColIndexes, const std::vector<int>& iRowIndexes, const std::vector<std::string>& iAliasNames = {}, const bool iDistinct = false);

