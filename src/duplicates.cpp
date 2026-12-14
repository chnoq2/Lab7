#include "duplicates.h"

#include <boost/crc.hpp>
#include <boost/hash2/md5.hpp>

#include <algorithm>
#include <fstream>
#include <stdexcept>
#include <utility>
#include <variant>

namespace {

using BlockHash = std::variant<std::uint32_t, boost::hash2::md5_128::result_type>;

BlockHash hashBlock(const std::vector<char>& buffer, HashAlgorithm algorithm) {
    if (algorithm == HashAlgorithm::crc32) {
        boost::crc_32_type crc;
        crc.process_bytes(buffer.data(), buffer.size());
        return static_cast<std::uint32_t>(crc.checksum());
    }

    boost::hash2::md5_128 md5;
    md5.update(buffer.data(), buffer.size());
    return md5.result();
}

struct File {
    const std::filesystem::path& path;
    std::vector<BlockHash> hashes;

    const BlockHash& blockHash(std::ifstream& input, std::size_t index, std::uintmax_t offset,
                               std::size_t bytes, std::vector<char>& buffer, HashAlgorithm algorithm) {
        if (index == hashes.size()) {
            if (!input.is_open()) {
                input.rdbuf()->pubsetbuf(nullptr, 0);
                input.open(path, std::ios::binary);
                input.seekg(static_cast<std::streamoff>(offset));
            }

            if (!input.read(buffer.data(), static_cast<std::streamsize>(bytes))) {
                throw std::runtime_error("Cannot read file: " + path.u8string());
            }
            std::fill(buffer.begin() + bytes, buffer.end(), '\0');
            hashes.push_back(hashBlock(buffer, algorithm));
        }
        return hashes[index];
    }
};

bool sameContent(File& first, File& second, std::uintmax_t size, std::vector<char>& buffer,
                 HashAlgorithm algorithm) {
    std::ifstream firstInput;
    std::ifstream secondInput;
    std::uintmax_t offset = 0;
    for (std::size_t index = 0; offset < size; ++index) {
        const auto bytes = static_cast<std::size_t>(std::min<std::uintmax_t>(size - offset, buffer.size()));
        const auto& firstHash = first.blockHash(firstInput, index, offset, bytes, buffer, algorithm);
        const auto& secondHash = second.blockHash(secondInput, index, offset, bytes, buffer, algorithm);
        if (!(firstHash == secondHash)) {
            return false;
        }
        offset += bytes;
    }
    return true;
}

}

std::vector<FileGroup> findDuplicates(const FilesBySize& filesBySize, std::size_t blockSize,
                                      HashAlgorithm algorithm) {
    std::vector<FileGroup> groups;
    std::vector<char> buffer;

    for (const auto& [size, paths] : filesBySize) {
        if (paths.size() < 2) {
            continue;
        }
        if (size != 0 && buffer.empty()) {
            buffer.resize(blockSize);
        }

        std::vector<File> files;
        for (const auto& path : paths) {
            files.push_back({path, {}});
        }

        std::vector<bool> grouped(files.size(), false);
        for (std::size_t first = 0; first + 1 < files.size(); ++first) {
            if (grouped[first]) {
                continue;
            }
            FileGroup group{files[first].path};
            for (std::size_t second = first + 1; second < files.size(); ++second) {
                if (!grouped[second] && sameContent(files[first], files[second], size, buffer, algorithm)) {
                    group.push_back(files[second].path);
                    grouped[second] = true;
                }
            }
            if (group.size() > 1) {
                groups.push_back(std::move(group));
            }
        }
    }
    return groups;
}
