// Bound mid-frame submissions using the selected device, while retaining explicit overrides.
#pragma once
#include <cstdlib>
#include <cstring>

namespace SdlGpuFlushPolicy {
constexpr unsigned LegacyLimit = 3;
constexpr unsigned DiscreteVulkanLimit = 5;
constexpr int MinimumSystemRamMiB = 8192;

inline unsigned AutomaticLimit(bool linuxHost, const char *backend, bool discrete, int systemRamMiB)
{
    return linuxHost && backend && std::strcmp(backend, "vulkan") == 0 && discrete &&
        systemRamMiB >= MinimumSystemRamMiB ? DiscreteVulkanLimit : LegacyLimit;
}

inline unsigned Select(bool linuxHost, const char *backend, bool discrete, int systemRamMiB,
    const char *explicitLimit)
{
    // Preserve the original strtoul semantics, including explicit 0 and empty values.
    return explicitLimit ? static_cast<unsigned>(std::strtoul(explicitLimit, nullptr, 10)) :
        AutomaticLimit(linuxHost, backend, discrete, systemRamMiB);
}
}
