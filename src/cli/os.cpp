#include <chrono>
#include <cstdio>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "os.hpp"

#ifdef _WIN32
#include <io.h>

#ifndef NOMINMAX
#define NOMINMAX
#endif
// clang-format off
#include <windows.h>
#include <shellapi.h>
// clang-format on
#else
#include <cerrno>

#include <fcntl.h>
#include <spawn.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#endif

namespace {

[[noreturn]] void not_found() {
  throw std::runtime_error{"Rocq executable not found on PATH; activate the opam switch containing Rocq"};
}

#ifdef _WIN32

std::wstring quote(const std::wstring& argument) {
  std::wstring result = L"\"";
  std::size_t backslashes = 0;
  for (wchar_t ch : argument) {
    if (ch == L'\\') {
      ++backslashes;
    } else if (ch == L'\"') {
      result.append(backslashes * 2 + 1, L'\\');
      result += ch;
      backslashes = 0;
    } else {
      result.append(backslashes, L'\\');
      result += ch;
      backslashes = 0;
    }
  }
  result.append(backslashes * 2, L'\\');
  return result + L'\"';
}

[[noreturn]] void windows_error(const char* message, DWORD code) {
  throw std::system_error{static_cast<int>(code), std::system_category(), message};
}

std::filesystem::path find_rocq() {
  DWORD size = GetEnvironmentVariableW(L"PATH", nullptr, 0);
  if (!size) not_found();
  std::wstring path(size, L'\0');
  DWORD length = GetEnvironmentVariableW(L"PATH", path.data(), size);
  if (!length || length >= size) windows_error("cannot read PATH", GetLastError());
  path.resize(length);
  std::size_t begin = 0;
  for (;;) {
    auto end = path.find(L';', begin);
    auto entry = path.substr(begin, end - begin);
    if (entry.size() >= 2 && entry.front() == L'\"' && entry.back() == L'\"') entry = entry.substr(1, entry.size() - 2);
    std::error_code error;
    auto candidate =
        std::filesystem::absolute(std::filesystem::path{entry.empty() ? L"." : entry} / L"rocq.exe", error);
    if (!error) {
      auto attributes = GetFileAttributesW(candidate.c_str());
      if (attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY)) return candidate;
    }
    if (end == std::wstring::npos) break;
    begin = end + 1;
  }
  not_found();
}

#else

void check_action(int error) {
  if (error) throw std::system_error{error, std::generic_category(), "cannot configure Rocq process"};
}

#endif

}  // namespace

struct file_lock::impl {
#ifdef _WIN32
  HANDLE handle = INVALID_HANDLE_VALUE;
  ~implementation() {
    if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle);
  }
#else
  int fd = -1;
  ~impl() {
    if (fd != -1) close(fd);
  }
#endif
};

file_lock::file_lock(const std::filesystem::path& path) : impl_{std::make_unique<impl>()} {
  // Rocq inherits the lock so it survives if the CLI exits while Rocq is running.
#ifdef _WIN32
  SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
  for (;;) {
    impl_->handle = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, &attributes, OPEN_ALWAYS,
                                FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (impl_->handle != INVALID_HANDLE_VALUE) break;
    DWORD error = GetLastError();
    if (error != ERROR_SHARING_VIOLATION && error != ERROR_LOCK_VIOLATION)
      windows_error("cannot open compilation lock", error);
    Sleep(50);
  }
  BY_HANDLE_FILE_INFORMATION info{};
  if (!GetFileInformationByHandle(impl_->handle, &info))
    windows_error("cannot inspect compilation lock", GetLastError());
  if (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)
    throw std::runtime_error{"compilation lock cannot be a symbolic link"};
#else
  int flags = O_RDWR | O_CREAT;
#ifdef O_NOFOLLOW
  flags |= O_NOFOLLOW;
#endif
  impl_->fd = open(path.c_str(), flags, 0600);
  if (impl_->fd == -1) throw std::system_error{errno, std::generic_category(), "cannot open compilation lock"};
  while (flock(impl_->fd, LOCK_EX) == -1) {
    if (errno != EINTR) throw std::system_error{errno, std::generic_category(), "cannot lock compilation workspace"};
  }
#endif
}

file_lock::~file_lock() = default;

std::vector<std::string> command_line(int argc, char** argv) {
#ifdef _WIN32
  (void)argc;
  (void)argv;
  int wide_argc = 0;
  auto wide_argv = CommandLineToArgvW(GetCommandLineW(), &wide_argc);
  if (!wide_argv) windows_error("cannot read arguments", GetLastError());
  std::vector<std::string> arguments;
  try {
    for (int i = 0; i < wide_argc; ++i) {
      int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide_argv[i], -1, nullptr, 0, nullptr, nullptr);
      if (!size) windows_error("invalid argument", GetLastError());
      std::string argument(static_cast<std::size_t>(size), '\0');
      if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide_argv[i], -1, argument.data(), size, nullptr,
                               nullptr))
        windows_error("invalid argument", GetLastError());
      argument.pop_back();
      arguments.push_back(std::move(argument));
    }
  } catch (...) {
    LocalFree(wide_argv);
    throw;
  }
  LocalFree(wide_argv);
  return arguments;
#else
  return std::vector<std::string>(argv, argv + argc);
#endif
}

std::filesystem::path path_from_utf8(const std::string& path) {
  return std::filesystem::path{std::u8string(path.begin(), path.end())};
}

std::string path_utf8(const std::filesystem::path& path) {
  auto text = path.u8string();
  return std::string(text.begin(), text.end());
}

std::filesystem::path unique_directory(const std::filesystem::path& parent, std::string_view prefix) {
  auto now = std::chrono::steady_clock::now().time_since_epoch().count();
  for (int i = 0; i < 1000; ++i) {
    auto candidate = parent / (std::string(prefix) + std::to_string(now) + "-" + std::to_string(i));
#ifndef _WIN32
    if (mkdir(candidate.c_str(), S_IRWXU) == 0) return candidate;
    if (errno == EEXIST) continue;
    throw std::filesystem::filesystem_error{"cannot create compilation directory", candidate,
                                            std::error_code{errno, std::generic_category()}};
#else
    std::error_code error;
    if (std::filesystem::create_directory(candidate, error)) return candidate;
    if (error) throw std::filesystem::filesystem_error{"cannot create compilation directory", candidate, error};
#endif
  }
  throw std::runtime_error{"cannot create a unique compilation directory"};
}

void ensure_private_directory(const std::filesystem::path& path) {
  std::filesystem::create_directory(path);
  if (!std::filesystem::is_directory(std::filesystem::symlink_status(path)))
    throw std::runtime_error("compilation workspace is not a directory: " + path_utf8(path));
#ifndef _WIN32
  std::filesystem::permissions(path, std::filesystem::perms::owner_all, std::filesystem::perm_options::replace);
#endif
}

bool is_terminal() {
#ifdef _WIN32
  return _isatty(_fileno(stdin)) != 0;
#else
  return isatty(fileno(stdin)) != 0;
#endif
}

std::size_t terminal_width() {
#ifdef _WIN32
  CONSOLE_SCREEN_BUFFER_INFO info{};
  if (GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info)) {
    int width = info.srWindow.Right - info.srWindow.Left + 1;
    if (width > 0) return static_cast<std::size_t>(width);
  }
#else
  winsize size{};
  if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0 && size.ws_col > 0) return size.ws_col;
#endif
  return 80;
}

process_result run_rocq(const std::vector<std::filesystem::path>& arguments, stdout_mode output) {
  bool discard_stdout = output == stdout_mode::discard;
#ifdef _WIN32
  class handle {
   public:
    explicit handle(HANDLE value) : value_{value} {}
    ~handle() {
      if (value_ && value_ != INVALID_HANDLE_VALUE) CloseHandle(value_);
    }
    handle(const handle&) = delete;
    handle& operator=(const handle&) = delete;
    HANDLE get() const { return value_; }

   private:
    HANDLE value_;
  };

  auto executable = find_rocq();
  SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
  handle input{CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &attributes, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr)};
  if (input.get() == INVALID_HANDLE_VALUE) windows_error("cannot open null input for Rocq", GetLastError());

  HANDLE error_copy = nullptr;
  if (!DuplicateHandle(GetCurrentProcess(), GetStdHandle(STD_ERROR_HANDLE), GetCurrentProcess(), &error_copy, 0, TRUE,
                       DUPLICATE_SAME_ACCESS))
    windows_error("cannot redirect Rocq diagnostics", GetLastError());
  handle error_output{error_copy};
  handle null_output{discard_stdout ? CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                                  &attributes, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr)
                                    : nullptr};
  if (discard_stdout && null_output.get() == INVALID_HANDLE_VALUE)
    windows_error("cannot redirect Rocq output", GetLastError());

  std::wstring command = quote(executable.native());
  for (const auto& argument : arguments) command += L" " + quote(argument.native());
  STARTUPINFOW startup{};
  startup.cb = sizeof(startup);
  startup.dwFlags = STARTF_USESTDHANDLES;
  startup.hStdInput = input.get();
  startup.hStdOutput = discard_stdout ? null_output.get() : error_output.get();
  startup.hStdError = error_output.get();
  PROCESS_INFORMATION info{};
  if (!CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &startup,
                      &info)) {
    auto error = GetLastError();
    if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) not_found();
    windows_error("cannot start Rocq", error);
  }
  handle process{info.hProcess};
  handle thread{info.hThread};
  if (WaitForSingleObject(process.get(), INFINITE) != WAIT_OBJECT_0)
    windows_error("cannot wait for Rocq", GetLastError());
  DWORD exit_code = 0;
  if (!GetExitCodeProcess(process.get(), &exit_code)) windows_error("cannot obtain Rocq exit status", GetLastError());
  return {.exit_code = static_cast<std::uint32_t>(exit_code), .signal = std::nullopt};
#else
  class spawn_actions {
   public:
    spawn_actions() {
      if (int error = posix_spawn_file_actions_init(&actions_))
        throw std::system_error{error, std::generic_category(), "cannot initialize Rocq process"};
    }
    ~spawn_actions() { posix_spawn_file_actions_destroy(&actions_); }
    spawn_actions(const spawn_actions&) = delete;
    spawn_actions& operator=(const spawn_actions&) = delete;
    posix_spawn_file_actions_t* get() { return &actions_; }

   private:
    posix_spawn_file_actions_t actions_;
  };

  spawn_actions actions;
  check_action(posix_spawn_file_actions_addopen(actions.get(), STDIN_FILENO, "/dev/null", O_RDONLY, 0));
  if (discard_stdout)
    check_action(posix_spawn_file_actions_addopen(actions.get(), STDOUT_FILENO, "/dev/null", O_WRONLY, 0));
  else
    check_action(posix_spawn_file_actions_adddup2(actions.get(), STDERR_FILENO, STDOUT_FILENO));

  std::vector<std::string> storage{"rocq"};
  for (const auto& argument : arguments) storage.push_back(argument.native());
  std::vector<char*> argv;
  for (auto& argument : storage) argv.push_back(argument.data());
  argv.push_back(nullptr);
  pid_t pid = 0;
  int error = posix_spawnp(&pid, "rocq", actions.get(), nullptr, argv.data(), environ);
  if (error == ENOENT) not_found();
  if (error) throw std::system_error{error, std::generic_category(), "cannot start Rocq"};

  int status = 0;
  pid_t waited;
  do {
    waited = waitpid(pid, &status, 0);
  } while (waited == -1 && errno == EINTR);
  if (waited == -1) throw std::system_error{errno, std::generic_category(), "cannot wait for Rocq"};
  if (WIFSIGNALED(status)) return {.exit_code = 0, .signal = WTERMSIG(status)};
  if (!WIFEXITED(status)) throw std::runtime_error{"Rocq did not exit normally"};
  return {.exit_code = static_cast<std::uint32_t>(WEXITSTATUS(status)), .signal = std::nullopt};
#endif
}
