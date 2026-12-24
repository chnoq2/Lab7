#include "duplicates.h"

#include <boost/nowide/args.hpp>
#include <boost/nowide/iostream.hpp>
#include <boost/program_options.hpp>
#include <boost/regex/icu.hpp>
#include <unicode/unistr.h>

#include <cstdint>
#include <filesystem>
#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
namespace po = boost::program_options;

boost::u32regex compileMask(const std::string& mask) {
    std::string pattern;
    for (const char character : mask) {
        if (character == '*') {
            pattern += ".*";
        } else if (character == '?') {
            pattern += '.';
        } else {
            if (std::string_view(R"(\.^$|()[]{}+)").find(character) != std::string_view::npos) {
                pattern += '\\';
            }
            pattern += character;
        }
    }

    return boost::make_u32regex(pattern, boost::regex::icase | boost::regex::mod_s);
}

bool matchesMasks(const fs::path& path, const std::vector<boost::u32regex>& masks) {
    if (masks.empty()) {
        return true;
    }

    const auto name = path.filename().u8string();
    for (const auto& mask : masks) {
        if (boost::u32regex_match(name, mask)) {
            return true;
        }
    }
    return false;
}

bool isExcludedDirectory(const fs::path& directory, const std::vector<fs::path>& excluded) {
    for (const auto& path : excluded) {
        if (fs::equivalent(directory, path)) {
            return true;
        }
    }
    return false;
}

bool isInsideExcludedDirectory(fs::path directory, const std::vector<fs::path>& excluded) {
    while (true) {
        if (isExcludedDirectory(directory, excluded)) {
            return true;
        }
        const auto parent = directory.parent_path();
        if (parent == directory) {
            return false;
        }
        directory = parent;
    }
}

bool addNewPath(const fs::path& path, std::map<std::string, FileGroup>& seenFiles) {
    std::string key;
    icu::UnicodeString::fromUTF8(path.u8string()).foldCase().toUTF8String(key);

    auto& seen = seenFiles[key];
    for (const auto& other : seen) {
        if (path == other ||
            (path.filename() == other.filename() &&
             fs::equivalent(path.parent_path(), other.parent_path()))) {
            return false;
        }
    }
    seen.push_back(path);
    return true;
}

int main(int argc, char* argv[]) {
    boost::nowide::args utf8Args(argc, argv);

    std::vector<std::string> directories;
    std::vector<std::string> excludedDirectories;
    std::vector<std::string> fileMasks;
    int depth;
    std::intmax_t minSize;
    std::intmax_t blockSize;
    std::string hashName;

    po::options_description options("Options");
    options.add_options()
        ("help,h", "Show help")
        ("scan,s", po::value(&directories)->multitoken()->composing()->required(),
         "Directories to scan")
        ("exclude,e", po::value(&excludedDirectories)->multitoken()->composing(),
         "Directories to skip, including their subdirectories")
        ("depth,d", po::value(&depth)->default_value(0), "Maximum scan depth")
        ("min-size,m", po::value(&minSize)->default_value(2), "Minimum file size in bytes")
        ("mask", po::value(&fileMasks)->multitoken()->composing(),
         "Case-insensitive file name masks (* and ?)")
        ("block-size,b", po::value(&blockSize)->default_value(4096), "Block size in bytes")
        ("hash", po::value(&hashName)->default_value("crc32"), "Hash algorithm (crc32 or md5)");

    try {
        po::variables_map arguments;
        po::store(po::parse_command_line(argc, argv, options), arguments);
        if (arguments.count("help") != 0) {
            boost::nowide::cout << options << '\n';
            return 0;
        }
        po::notify(arguments);

        if (depth < 0 || minSize < 0) {
            throw std::invalid_argument("Depth and minimum file size must be non-negative");
        }

        if (blockSize <= 0 ||
            static_cast<std::uintmax_t>(blockSize) > std::numeric_limits<std::size_t>::max() ||
            blockSize > std::numeric_limits<std::streamsize>::max()) {
            throw std::invalid_argument("Invalid block size");
        }

        if (hashName != "crc32" && hashName != "md5") {
            throw std::invalid_argument("Hash algorithm must be crc32 or md5");
        }
        const auto algorithm = hashName == "crc32" ? HashAlgorithm::crc32 : HashAlgorithm::md5;

        std::vector<fs::path> excluded;
        for (const auto& directory : excludedDirectories) {
            const auto path = fs::canonical(fs::u8path(directory));
            if (!fs::is_directory(path)) {
                throw std::invalid_argument("Excluded path is not a directory: " + directory);
            }
            excluded.push_back(path);
        }

        std::vector<boost::u32regex> masks;
        for (const auto& mask : fileMasks) {
            masks.push_back(compileMask(mask));
        }

        std::map<std::string, FileGroup> seenFiles;
        FilesBySize filesBySize;
        for (const auto& directory : directories) {
            const auto root = fs::canonical(fs::u8path(directory));
            if (!excluded.empty() && isInsideExcludedDirectory(root, excluded)) {
                continue;
            }
            for (fs::recursive_directory_iterator entry(root), end; entry != end; ++entry) {
                const auto status = entry->symlink_status();
                if (entry.depth() == depth ||
                    (fs::is_directory(status) && isExcludedDirectory(entry->path(), excluded))) {
                    entry.disable_recursion_pending();
                }
                if (fs::is_regular_file(status) &&
                    matchesMasks(entry->path(), masks)) {
                    const auto size = entry->file_size();
                    if (size >= static_cast<std::uintmax_t>(minSize) &&
                        addNewPath(entry->path(), seenFiles)) {
                        filesBySize[size].push_back(entry->path());
                    }
                }
            }
        }

        const auto duplicates = findDuplicates(filesBySize, static_cast<std::size_t>(blockSize), algorithm);
        for (std::size_t index = 0; index < duplicates.size(); ++index) {
            if (index != 0) {
                boost::nowide::cout << '\n';
            }
            for (const auto& path : duplicates[index]) {
                boost::nowide::cout << path.u8string() << '\n';
            }
        }
    } catch (const std::exception& error) {
        boost::nowide::cerr << "bayan: " << error.what() << '\n';
        return 1;
    }
}
