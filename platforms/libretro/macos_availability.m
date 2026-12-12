#import <Foundation/Foundation.h>
#include <mach-o/loader.h>
#include <stdint.h>

/* Standalone macOS SDKs can lack the compiler-rt helper used by SDL's @available checks. */
int32_t __isPlatformVersionAtLeast(uint32_t platform, uint32_t major, uint32_t minor, uint32_t patch)
{
    if (platform != PLATFORM_MACOS)
        return 0;

    NSOperatingSystemVersion version = { major, minor, patch };
    return [[NSProcessInfo processInfo] isOperatingSystemAtLeastVersion:version];
}
