#include <csignal>
#if defined(_WIN32)
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <process.h>
#include <windows.h>
#else
#include <execinfo.h>
#include <signal.h>
#include <unistd.h>
#endif
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <string>

#include "Lib/writefolder.h"
#include "check.h"
#include "testnames.h"
#if defined(MCG_WATCH_REAL_FOLDERS)
#include "own_home.h"
#endif

namespace check {
std::vector<Test>& registry() {
  static std::vector<Test> tests;
  return tests;
}
int failures = 0;
}  // namespace check

const char* mcg_test_tmp() {
  // Never freed: the exit's cleanup runs after the statics are gone.
  static const std::string* dir = new std::string([] {
    namespace fs = std::filesystem;
    const fs::path root = fs::path(MCG_TEST_TMP_ROOT) / "test-tmp";
    std::error_code ec;
#if !defined(_WIN32)
    // The folders of runs that died (no process of that id) cleared.
    for (const fs::directory_entry& e : fs::directory_iterator(root, ec)) {
      const long pid = std::strtol(e.path().filename().string().c_str(), nullptr, 10);
      if (pid > 0 && kill(static_cast<pid_t>(pid), 0) != 0) fs::remove_all(e.path(), ec);
    }
    const long me = static_cast<long>(getpid());
#else
    const long me = static_cast<long>(_getpid());
#endif
    const fs::path d = root / std::to_string(me);
    fs::remove_all(d, ec);
    fs::create_directories(d, ec);
    return d.generic_string();
  }());
  static const bool cleanup = (std::atexit([] {
    std::error_code ec;
    std::filesystem::remove_all(*dir, ec);
  }), true);
  (void)cleanup;
  return dir->c_str();
}

#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define MCG_ASAN 1
#endif
#endif

#if !defined(_WIN32) && !defined(MCG_ASAN)
namespace {
// A crash prints where it happened and leaves at once (no crash report to wait on).
void on_crash(int sig) {
  void* frames[48];
  const int n = backtrace(frames, 48);
  const char msg[] = "tests: crashed, backtrace:\n";
  write(2, msg, sizeof msg - 1);
  backtrace_symbols_fd(frames, n, 2);
  _exit(128 + sig);
}
}  // namespace
#endif

namespace {
const char* running = "";  // the test running, named by a crash or an uncaught exception
}

int main(int argc, char** argv) {
  // Tests are chosen through MCG_TEST, never by arguments: a name given as one would be ignored and the whole
  // program run in its place.
  if (argc > 1) {
    std::fprintf(stderr,
                 "%s: takes no arguments (got \"%s\"). Choose tests with MCG_TEST=name[,name...] (MCG_SKIP to leave "
                 "some out), or through the ledger: python3 tools/test_ledger.py run <binary> --tests a,b\n",
                 argv[0], argv[1]);
    return 2;
  }
#if defined(_WIN32)
  // No crash dialogs: a test that crashes exits (the run is often headless).
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
  _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
  // Windows' CRT has no line buffering (and takes size 0 as an invalid argument): unbuffered there.
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  std::signal(SIGABRT, [](int) {
    std::fprintf(stderr, "tests: %s aborted\n", running);
    std::_Exit(3);
  });
#else
  // On the Mac every test program stays a background process, never taking the keyboard (SDL reads this).
  setenv("SDL_MAC_BACKGROUND_APP", "1", 1);
#if !defined(MCG_ASAN)
  static char alt[1 << 16];
  stack_t ss{};
  ss.ss_sp = alt, ss.ss_size = sizeof alt;
  sigaltstack(&ss, nullptr);
  for (int sig : {SIGABRT, SIGSEGV, SIGBUS, SIGILL, SIGFPE}) {
    struct sigaction sa{};
    sa.sa_handler = on_crash;
    sa.sa_flags = SA_ONSTACK;
    sigaction(sig, &sa, nullptr);
  }
#endif
  std::setvbuf(stdout, nullptr, _IOLBF, 0);
#endif
  // MCG_TEST=name runs only the test of that name; a,b,c any of them (whole names: tests/testnames.h).
  // MCG_SKIP=name (the same form) leaves those out. tools/test_ledger.py sets MCG_TEST.
  const char* only = std::getenv("MCG_TEST");
  const char* skip = std::getenv("MCG_SKIP");
  auto wanted = [&](const char* name) {
    if (skip && test_name_listed(skip, name)) return false;
    return !only || test_name_listed(only, name);
  };
  // An exception no test caught names itself and the test (else only an abort's exit code is left).
  std::set_terminate([] {
    try {
      if (std::exception_ptr e = std::current_exception()) std::rethrow_exception(e);
      std::fprintf(stderr, "tests: %s ended (std::terminate)\n", running);
    } catch (const std::exception& e) {
      std::fprintf(stderr, "tests: %s threw %s\n", running, e.what());
    } catch (...) {
      std::fprintf(stderr, "tests: %s threw something not a std::exception\n", running);
    }
    std::_Exit(3);
  });
#if defined(MCG_WATCH_REAL_FOLDERS)
  // The player's real folders (the family's, and this game's under the user-data folder, with and without the family
  // folder above it), noted before any test runs: a test that makes or changes one fails the run (MC1-438).
  std::vector<rekit_test::RealPlace> real = rekit_test::watch({"MechCommander Gold Rebuild"});
  if (const std::string base = rekit_test::real_user_data_base(); !base.empty())
    real.push_back(rekit_test::look(std::filesystem::path(base) / "MechCommander Gold Rebuild", true));
#endif
  size_t ran = 0;
  for (const check::Test& t : check::registry()) {
    if (!wanted(t.name)) continue;
    ++ran;
    running = t.name;
    if (std::getenv("MCG_TEST_TRACE")) std::fprintf(stderr, "start %s\n", t.name);
    const int before = check::failures;
    // A Fatal's report (default.1st, default.err) goes to the build's scratch folder, not the working folder.
    const std::string reports = std::string(mcg_test_tmp()) + "/reports";
    std::filesystem::create_directories(reports);
    setWriteFolder(reports);
    t.fn();
    std::printf("%s %s\n", check::failures == before ? "ok  " : "FAIL", t.name);
  }
#if defined(MCG_WATCH_REAL_FOLDERS)
  for (const std::string& what : rekit_test::changed(real)) {
    std::printf("FAILED a real folder: %s\n", what.c_str());
    ++check::failures;
  }
#endif
  std::printf("%zu tests, %d failed checks\n", ran, check::failures);
  return check::failures == 0 ? 0 : 1;
}
