#pragma once

namespace MyClientSigs {
struct Version {
    unsigned major, minor, patch;
};
Version RunningVersion();
}
