#include "network/transport.h"

#include <cstring>

namespace net {

NetStart netStartOption;

bool parseNetStart(int argc, char** argv, int* i, NetStart* out, std::string* error) {
  const char* a = argv[*i];
  const bool host = std::strcmp(a, "--host") == 0, join = std::strcmp(a, "--join") == 0;
  if (!host && !join) return false;
  if (out->mode != NetStart::kNone) {
    *error = "only one of --host and --join, once";
    ++*i;
    return true;
  }
  if (host) {
    out->mode = NetStart::kHost;
    ++*i;
    return true;
  }
  if (*i + 1 >= argc || argv[*i + 1][0] == '\0' || std::strncmp(argv[*i + 1], "--", 2) == 0) {
    *error = "--join needs an address: --join HOST[:PORT]";
    ++*i;
    return true;
  }
  out->mode = NetStart::kJoin;
  out->address = argv[*i + 1];
  *i += 2;
  return true;
}

}
