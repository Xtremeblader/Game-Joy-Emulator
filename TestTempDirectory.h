#pragma once
#include <filesystem>
#include <random>
#include <stdexcept>

// Atomically reserve a unique test directory on both Windows and Unix.
inline std::filesystem::path testTempDirectory(const char* prefix){
    std::random_device random;
    for(int attempt=0; attempt<100; ++attempt){
        auto path = std::filesystem::temp_directory_path() /
            (std::string(prefix) + std::to_string(random()));
        std::error_code error;
        if(std::filesystem::create_directory(path, error)) return path;
        if(error) throw std::filesystem::filesystem_error("Create test directory", path, error);
    }
    throw std::runtime_error("Cannot reserve test directory");
}
