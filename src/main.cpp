#include <exception>
#include <filesystem>
#include <iostream>
#include <string_view>

#include "tysk/archive.hpp"

namespace fs = std::filesystem;

namespace {
void print_help() {
  std::cout << "usage:\n"
            << "  tysk c <source> [archive]         create an archive\n"
            << "  tysk x <archive> [destination]    extract an archive\n"
            << "  tysk help                         show this help\n";
}

void print_try_help() {
  std::cerr << "Try 'tysk help' for more information.\n";
}
}  // namespace

int main(int argc, char* argv[]) {
  if (argc < 2) {
    std::cerr << "tysk: missing command\n";
    print_try_help();
    return 1;
  }

  const std::string_view command{argv[1]};
  if (command == "help") {
    print_help();
    return 0;
  }

  if (argc < 3) {
    std::cerr << "tysk: missing path\n";
    print_try_help();
    return 1;
  }
  if (argc > 4) {
    std::cerr << "tysk: too many arguments\n";
    print_try_help();
    return 1;
  }

  try {
    if (command == "c") {
      const fs::path source{argv[2]};
      fs::path archive{};
      if (argc == 4) {
        archive = argv[3];
      } else {
        auto name = source.filename();
        if (name.empty()) {
          name = source.parent_path().filename();
        }
        archive = name;
        archive += ".tysk";
      }
      tysk::create_archive(source, archive);
      return 0;
    }

    if (command == "x") {
      const fs::path destination =
          argc == 4 ? fs::path{argv[3]} : fs::current_path();
      tysk::extract_archive(argv[2], destination);
      return 0;
    }
  } catch (const std::exception& e) {
    std::cerr << "tysk: " << e.what() << '\n';
    return 1;
  }

  std::cerr << "tysk: unknown command '" << command << "'\n";
  print_try_help();
  return 1;
}