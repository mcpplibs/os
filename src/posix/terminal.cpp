// Whether this program is in its terminal's foreground process group.
module;
#include <unistd.h>

module mcpplibs.os.terminal;

namespace mcpplibs::os::terminal::sys {
// A terminal that is not the controlling one has no group to be outside of.
bool foreground(int position) {
    const auto group = ::tcgetpgrp(position);
    return group < 0 || group == ::getpgrp();
}
}  // namespace mcpplibs::os::terminal::sys
