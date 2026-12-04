#pragma once

#include <stdlib.h>

#ifdef _WIN32
// Renderer options read the CRT environment through getenv.
inline int setenv(const char *name, const char *value, int overwrite)
{
    return !overwrite && getenv(name) ? 0 : _putenv_s(name, value);
}

inline int unsetenv(const char *name)
{
    return _putenv_s(name, "");
}
#endif
