#include "build_info.h"

namespace mcg {

#if defined(MCG_RELEASE_TAG)
extern "C"
#if defined(__GNUC__) || defined(__clang__)
    __attribute__((used))
#endif
    const char mcg_program_stamp[] = "MW3-PROGRAM-VERSION:" MCG_RELEASE_TAG;
#endif

const char* version() { return MCG_VERSION; }
int build_number() { return MCG_BUILD_NUMBER; }
const char* program_name() { return "MechCommander Gold Rebuild"; }

}
