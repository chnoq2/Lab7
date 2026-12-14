#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <vector>

enum class HashAlgorithm {
    crc32,
    md5
};

using FileGroup = std::vector<std::filesystem::path>;
using FilesBySize = std::map<std::uintmax_t, FileGroup>;

std::vector<FileGroup> findDuplicates(const FilesBySize& filesBySize, std::size_t blockSize, HashAlgorithm algorithm);
