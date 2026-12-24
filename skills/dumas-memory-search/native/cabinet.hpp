#pragma once
#include <filesystem>
#include <string>
#include <vector>
namespace memory_search {struct CabinetEntry {std::string name;long long size;};std::vector<CabinetEntry> list_cabinet(const std::filesystem::path& cabinet);void extract_cabinet(const std::filesystem::path& cabinet,const std::string& member,const std::filesystem::path& output);}
