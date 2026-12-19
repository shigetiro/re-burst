// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef PREBURST_DESKTOP_H
#define PREBURST_DESKTOP_H

#include <sonar/window.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// Fills `out` with `<exe_dir>/userdata` and returns 1 if `<exe_dir>/preburst.portable` exists; else returns 0.
int preburst_desktop_portable_user_dir(char* out, size_t capacity);

// Resolves `preburst.pkg` for an interactive desktop launch when `--package` was omitted.
// If no package is found yet and `allow_prompt` is non-zero, prompts the user for their GPOE8P rev 2 ISO/GCM
// (or uses `disc_override` if non-NULL) and runs `preburst-import` into the target data/local directory.
// Returns 1 if `out_pkg` holds an existing package path, 0 if cancelled or missing, -1 on error.
int preburst_desktop_resolve_package(int portable, const char* disc_override, int allow_prompt, char* out_pkg,
                                     size_t capacity);

// Applies the embedded application icon to `window`.
void preburst_desktop_set_icon(sl_window window);

#ifdef __cplusplus
}
#endif

#endif
