#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

std::vector<std::string> command_line(int argc, char** argv);
std::filesystem::path path_from_utf8(const std::string& path);
std::string path_utf8(const std::filesystem::path& path);
std::filesystem::path unique_directory(const std::filesystem::path& parent, std::string_view prefix);
void ensure_private_directory(const std::filesystem::path& path);
bool is_terminal();
std::size_t terminal_width();

class file_lock {
 public:
  explicit file_lock(const std::filesystem::path& path);
  ~file_lock();
  file_lock(const file_lock&) = delete;
  file_lock& operator=(const file_lock&) = delete;

 private:
  struct impl;
  std::unique_ptr<impl> impl_;
};

struct process_result {
  std::uint32_t exit_code = 0;
  std::optional<int> signal;

  bool succeeded() const { return !signal && exit_code == 0; }
};

enum class stdout_mode : bool { forward_to_stderr, discard };

process_result run_rocq(const std::vector<std::filesystem::path>& arguments, stdout_mode output);
