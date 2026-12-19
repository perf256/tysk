#pragma once

#include <filesystem>

namespace tysk {
void create_archive(const std::filesystem::path& source,
                    const std::filesystem::path& archive);
}
