#ifndef ASSETSUITE_VERSION_H
#define ASSETSUITE_VERSION_H

// Version of the AssetSuite SDK these headers belong to. Compare it with
// GetVersion at run time to check that the loaded DLL matches the headers you
// compiled against. This header holds only macros so that the DLL's resource
// script can include it too.

#define ASSETSUITE_VERSION_MAJOR 2
#define ASSETSUITE_VERSION_MINOR 0
#define ASSETSUITE_VERSION_PATCH 0

#define ASSETSUITE_VERSION_STRINGIZE_(x) #x
#define ASSETSUITE_VERSION_STRINGIZE(x) ASSETSUITE_VERSION_STRINGIZE_(x)

// "2.0.0"
#define ASSETSUITE_VERSION_STRING \
	ASSETSUITE_VERSION_STRINGIZE(ASSETSUITE_VERSION_MAJOR) "." \
	ASSETSUITE_VERSION_STRINGIZE(ASSETSUITE_VERSION_MINOR) "." \
	ASSETSUITE_VERSION_STRINGIZE(ASSETSUITE_VERSION_PATCH)

// A single number for compile-time checks, such as
// #if ASSETSUITE_VERSION >= ASSETSUITE_MAKE_VERSION(2, 1, 0)
#define ASSETSUITE_MAKE_VERSION(major, minor, patch) (((major) * 10000) + ((minor) * 100) + (patch))
#define ASSETSUITE_VERSION \
	ASSETSUITE_MAKE_VERSION(ASSETSUITE_VERSION_MAJOR, ASSETSUITE_VERSION_MINOR, ASSETSUITE_VERSION_PATCH)

#endif
