// SPDX-License-Identifier: GPL-3.0-or-later
#if !defined(_WIN32) && !defined(__APPLE__) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include "preburst_desktop.h"

#if !defined(__DREAMCAST__)
#include "preburst_icon.h"
#endif

#include <sonar/fs.h>

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <direct.h>
#include <io.h>
#include <windows.h>
#define PREBURST_SEP '\\'
#else
#include <limits.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif
#define PREBURST_SEP '/'
#endif

static int path_is_file(const char* path) {
    if (!path || !path[0])
        return 0;
#if defined(_WIN32)
    DWORD attr = GetFileAttributesA(path);
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) == 0;
#else
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
#endif
}

static int path_is_exec(const char* path) {
    if (!path_is_file(path))
        return 0;
#if defined(_WIN32)
    return 1;
#else
    return access(path, X_OK) == 0;
#endif
}

static int make_dirs_recursive(const char* dir) {
    char buf[4096];
    size_t len;
    if (!dir || !dir[0])
        return 0;
    len = strlen(dir);
    if (len >= sizeof buf)
        return 0;
    memcpy(buf, dir, len + 1);
    for (size_t i = 1; i < len; ++i) {
        if (buf[i] == '/' || buf[i] == '\\') {
            char saved = buf[i];
            if (i == 2 && buf[1] == ':') {
                continue;
            }
            buf[i] = '\0';
#if defined(_WIN32)
            (void)_mkdir(buf);
#else
            (void)mkdir(buf, 0755);
#endif
            buf[i] = saved;
        }
    }
#if defined(_WIN32)
    if (_mkdir(buf) != 0 && errno != EEXIST)
        return 0;
#else
    if (mkdir(buf, 0755) != 0 && errno != EEXIST)
        return 0;
#endif
    return 1;
}

static int join_path(char* out, size_t cap, const char* a, const char* b) {
    size_t la, lb;
    int need_sep;
    if (!a || !b || !a[0])
        return 0;
    la = strlen(a);
    lb = strlen(b);
    need_sep = (a[la - 1] != '/' && a[la - 1] != '\\') ? 1 : 0;
    if (la + (size_t)need_sep + lb + 1 > cap)
        return 0;
    memcpy(out, a, la);
    if (need_sep)
        out[la] = PREBURST_SEP;
    memcpy(out + la + (size_t)need_sep, b, lb + 1);
    return 1;
}

static int parent_dir(const char* path, char* out, size_t cap) {
    size_t len;
    if (!path || !path[0])
        return 0;
    len = strlen(path);
    while (len > 1 && (path[len - 1] == '/' || path[len - 1] == '\\'))
        --len;
    while (len > 0 && path[len - 1] != '/' && path[len - 1] != '\\')
        --len;
    while (len > 1 && (path[len - 1] == '/' || path[len - 1] == '\\')) {
        if (len == 3 && path[1] == ':')
            break;
        --len;
    }
    if (len == 0 || len + 1 > cap)
        return 0;
    memcpy(out, path, len);
    out[len] = '\0';
    return 1;
}

static int get_exe_dir(char* out, size_t cap) {
    char exe[4096];
#if defined(_WIN32)
    DWORD n = GetModuleFileNameA(NULL, exe, (DWORD)sizeof exe);
    if (n == 0 || n >= sizeof exe)
        return 0;
#elif defined(__APPLE__)
    uint32_t size = (uint32_t)sizeof exe;
    char resolved[4096];
    if (_NSGetExecutablePath(exe, &size) != 0)
        return 0;
    if (realpath(exe, resolved) != NULL)
        snprintf(exe, sizeof exe, "%s", resolved);
#else
    ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (n <= 0 || (size_t)n >= sizeof exe)
        return 0;
    exe[n] = '\0';
#endif
    return parent_dir(exe, out, cap);
}

int preburst_desktop_portable_user_dir(char* out, size_t capacity) {
    char exe_dir[4096];
    char marker[4096];
    if (!get_exe_dir(exe_dir, sizeof exe_dir))
        return 0;
    if (!join_path(marker, sizeof marker, exe_dir, "preburst.portable"))
        return 0;
    if (!path_is_file(marker))
        return 0;
    return join_path(out, capacity, exe_dir, "userdata");
}

static void trim_crlf_and_quotes(char* s) {
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == '\n' || s[len - 1] == '\r' || s[len - 1] == ' ' || s[len - 1] == '\t'))
        s[--len] = '\0';
    while (*s == ' ' || *s == '\t') {
        memmove(s, s + 1, strlen(s));
        --len;
    }
    if (len >= 2 && ((s[0] == '"' && s[len - 1] == '"') || (s[0] == '\'' && s[len - 1] == '\''))) {
        memmove(s, s + 1, len - 2);
        s[len - 2] = '\0';
    }
}

#if !defined(_WIN32)
static int command_exists(const char* name) {
    const char* path_env = getenv("PATH");
    char copy[4096];
    char candidate[4096];
    char* saveptr = NULL;
    char* dir;
    if (!path_env || strlen(path_env) >= sizeof copy)
        return 0;
    snprintf(copy, sizeof copy, "%s", path_env);
    for (dir = strtok_r(copy, ":", &saveptr); dir != NULL; dir = strtok_r(NULL, ":", &saveptr)) {
        if (join_path(candidate, sizeof candidate, dir, name) && path_is_exec(candidate))
            return 1;
    }
    return 0;
}

static int run_capture_line(const char* const argv[], char* out, size_t cap) {
    int pipefd[2];
    pid_t pid;
    size_t used = 0;
    int status = 0;
    if (pipe(pipefd) != 0)
        return 0;
    pid = fork();
    if (pid < 0) {
        close(pipefd[0]);
        close(pipefd[1]);
        return 0;
    }
    if (pid == 0) {
        close(pipefd[0]);
        dup2(pipefd[1], STDOUT_FILENO);
        close(pipefd[1]);
        execvp(argv[0], (char* const*)argv);
        _exit(127);
    }
    close(pipefd[1]);
    while (used + 1 < cap) {
        ssize_t r = read(pipefd[0], out + used, cap - 1 - used);
        if (r <= 0)
            break;
        used += (size_t)r;
    }
    out[used] = '\0';
    close(pipefd[0]);
    if (waitpid(pid, &status, 0) < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0)
        return 0;
    trim_crlf_and_quotes(out);
    return out[0] != '\0';
}
#endif

static void show_error_dialog(const char* title, const char* message) {
    fprintf(stderr, "%s: %s\n", title, message);
#if defined(_WIN32)
    MessageBoxA(NULL, message, title, MB_OK | MB_ICONERROR);
#elif defined(__APPLE__)
    const char* argv[] = {"osascript",
                          "-e",
                          "on run argv\ndisplay alert (item 1 of argv) message (item 2 of argv) as critical\nend run",
                          title,
                          message,
                          NULL};
    pid_t pid = fork();
    if (pid == 0) {
        execvp(argv[0], (char* const*)argv);
        _exit(127);
    }
    if (pid > 0) {
        int st = 0;
        (void)waitpid(pid, &st, 0);
    }
#else
    if (getenv("DISPLAY") != NULL || getenv("WAYLAND_DISPLAY") != NULL) {
        if (command_exists("zenity")) {
            const char* argv[] = {"zenity", "--error", "--title", title, "--text", message, NULL};
            pid_t pid = fork();
            if (pid == 0) {
                execvp(argv[0], (char* const*)argv);
                _exit(127);
            }
            if (pid > 0) {
                int st = 0;
                (void)waitpid(pid, &st, 0);
            }
        } else if (command_exists("kdialog")) {
            const char* argv[] = {"kdialog", "--title", title, "--error", message, NULL};
            pid_t pid = fork();
            if (pid == 0) {
                execvp(argv[0], (char* const*)argv);
                _exit(127);
            }
            if (pid > 0) {
                int st = 0;
                (void)waitpid(pid, &st, 0);
            }
        }
    }
#endif
}

static int prompt_iso_path(char* out, size_t cap) {
#if defined(_WIN32)
    {
        FILE* fp =
            _popen("powershell -NoProfile -NonInteractive -STA -Command \""
                   "Add-Type -AssemblyName System.Windows.Forms; "
                   "$d = New-Object System.Windows.Forms.OpenFileDialog; "
                   "$d.Title = 'Select Phantasy Star Online Ep I & II Plus (GPOE8P rev 2) ISO/GCM'; "
                   "$d.Filter = 'GameCube Disc Image (*.iso;*.gcm)|*.iso;*.gcm|All Files (*.*)|*.*'; "
                   "if ($d.ShowDialog() -eq [System.Windows.Forms.DialogResult]::OK) { Write-Output $d.FileName }\"",
                   "r");
        if (fp != NULL) {
            size_t used = 0;
            while (used + 1 < cap) {
                size_t n = fread(out + used, 1, cap - 1 - used, fp);
                if (n == 0)
                    break;
                used += n;
            }
            out[used] = '\0';
            int rc = _pclose(fp);
            trim_crlf_and_quotes(out);
            if (rc == 0 && out[0] != '\0')
                return 1;
        }
    }
    if (_isatty(_fileno(stdin))) {
        fprintf(stdout, "Enter path to your PSO Ep I & II Plus (GPOE8P rev 2) .iso/.gcm: ");
        fflush(stdout);
        if (fgets(out, (int)cap, stdin) != NULL) {
            trim_crlf_and_quotes(out);
            return out[0] != '\0';
        }
    }
    return 0;
#elif defined(__APPLE__)
    {
        const char* argv[] = {"osascript", "-e",
                              "try\n"
                              "set f to choose file with prompt \"Select Phantasy Star Online Ep I & II Plus (GPOE8P "
                              "rev 2) ISO or GCM:\" of type {\"iso\", \"gcm\"}\n"
                              "POSIX path of f\n"
                              "on error\n"
                              "\"\"\n"
                              "end try",
                              NULL};
        if (run_capture_line(argv, out, cap))
            return 1;
    }
    if (isatty(STDIN_FILENO)) {
        fprintf(stdout, "Enter path to your PSO Ep I & II Plus (GPOE8P rev 2) .iso/.gcm: ");
        fflush(stdout);
        if (fgets(out, (int)cap, stdin) != NULL) {
            trim_crlf_and_quotes(out);
            return out[0] != '\0';
        }
    }
    return 0;
#else
    if (getenv("DISPLAY") != NULL || getenv("WAYLAND_DISPLAY") != NULL) {
        if (command_exists("zenity")) {
            const char* argv[] = {"zenity",
                                  "--file-selection",
                                  "--title=Select PSO Ep I & II Plus (GPOE8P rev 2) Disc Image",
                                  "--file-filter=GameCube Disc Images (*.iso *.gcm) | *.iso *.gcm *.ISO *.GCM",
                                  "--file-filter=All Files | *",
                                  NULL};
            if (run_capture_line(argv, out, cap))
                return 1;
        } else if (command_exists("kdialog")) {
            const char* argv[] = {"kdialog",
                                  "--title",
                                  "Select PSO Ep I & II Plus (GPOE8P rev 2) Disc Image",
                                  "--getopenfilename",
                                  ".",
                                  "*.iso *.gcm|GameCube Disc Images",
                                  NULL};
            if (run_capture_line(argv, out, cap))
                return 1;
        }
    }
    if (isatty(STDIN_FILENO)) {
        fprintf(stdout, "Enter path to your PSO Ep I & II Plus (GPOE8P rev 2) .iso/.gcm: ");
        fflush(stdout);
        if (fgets(out, (int)cap, stdin) != NULL) {
            trim_crlf_and_quotes(out);
            return out[0] != '\0';
        }
    }
    return 0;
#endif
}

static int find_importer(char* out, size_t cap) {
    char exe_dir[4096];
#if defined(_WIN32)
    const char* name = "preburst-import.exe";
#else
    const char* name = "preburst-import";
#endif
    if (get_exe_dir(exe_dir, sizeof exe_dir) && join_path(out, cap, exe_dir, name) && path_is_exec(out))
        return 1;
#if !defined(_WIN32)
    if (command_exists(name)) {
        snprintf(out, cap, "%s", name);
        return 1;
    }
#endif
    return 0;
}

#if defined(_WIN32)
static void append_quoted_arg(char* dst, size_t cap, const char* arg) {
    size_t len = strlen(dst);
    int need_quotes = (arg[0] == '\0' || strchr(arg, ' ') != NULL || strchr(arg, '\t') != NULL);
    if (len > 0 && len + 1 < cap) {
        dst[len++] = ' ';
        dst[len] = '\0';
    }
    if (need_quotes && len + 1 < cap) {
        dst[len++] = '"';
        dst[len] = '\0';
    }
    for (const char* p = arg; *p != '\0' && len + 2 < cap; ++p) {
        if (*p == '"') {
            dst[len++] = '\\';
        }
        dst[len++] = *p;
    }
    if (need_quotes && len + 1 < cap) {
        dst[len++] = '"';
    }
    dst[len] = '\0';
}
#endif

static int run_importer_process(const char* importer, const char* disc, const char* pkg, const char* cache) {
    fprintf(stderr, "preburst_port: importing %s -> %s\n", disc, pkg);
#if defined(_WIN32)
    char cmdline[16384];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    DWORD exit_code = 1;
    cmdline[0] = '\0';
    append_quoted_arg(cmdline, sizeof cmdline, importer);
    append_quoted_arg(cmdline, sizeof cmdline, disc);
    append_quoted_arg(cmdline, sizeof cmdline, pkg);
    append_quoted_arg(cmdline, sizeof cmdline, cache);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    memset(&pi, 0, sizeof pi);
    if (!CreateProcessA(NULL, cmdline, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi))
        return 0;
    WaitForSingleObject(pi.hProcess, INFINITE);
    (void)GetExitCodeProcess(pi.hProcess, &exit_code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return exit_code == 0;
#else
#if !defined(__APPLE__)
    if (!isatty(STDIN_FILENO) && (getenv("DISPLAY") != NULL || getenv("WAYLAND_DISPLAY") != NULL) &&
        command_exists("zenity")) {
        int pipefd[2];
        pid_t imp_pid;
        pid_t zen_pid = -1;
        int imp_status = 0;
        if (pipe(pipefd) == 0) {
            zen_pid = fork();
            if (zen_pid == 0) {
                close(pipefd[1]);
                dup2(pipefd[0], STDIN_FILENO);
                close(pipefd[0]);
                const char* zargv[] = {"zenity",
                                       "--progress",
                                       "--pulsate",
                                       "--auto-close",
                                       "--no-cancel",
                                       "--title=pre:burst",
                                       "--text=Importing Phantasy Star Online disc assets (one-time setup)...",
                                       NULL};
                execvp(zargv[0], (char* const*)zargv);
                _exit(127);
            }
            close(pipefd[0]);
            imp_pid = fork();
            if (imp_pid == 0) {
                close(pipefd[1]);
                const char* iargv[] = {importer, disc, pkg, cache, NULL};
                execvp(iargv[0], (char* const*)iargv);
                _exit(127);
            }
            if (imp_pid > 0) {
                (void)waitpid(imp_pid, &imp_status, 0);
                close(pipefd[1]);
                if (zen_pid > 0) {
                    int zst = 0;
                    (void)waitpid(zen_pid, &zst, 0);
                }
                return WIFEXITED(imp_status) && WEXITSTATUS(imp_status) == 0;
            }
            close(pipefd[1]);
        }
    }
#endif
    pid_t pid = fork();
    int status = 0;
    if (pid < 0)
        return 0;
    if (pid == 0) {
        const char* argv[] = {importer, disc, pkg, cache, NULL};
        execvp(argv[0], (char* const*)argv);
        _exit(127);
    }
    if (waitpid(pid, &status, 0) < 0)
        return 0;
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
#endif
}

static int get_target_package_dir(int portable, char* out_dir, size_t cap) {
    char exe_dir[4096];
    const char* env_dir = getenv("PREBURST_PACKAGE_DIR");
    if (env_dir && env_dir[0]) {
        snprintf(out_dir, cap, "%s", env_dir);
        return 1;
    }
    if (portable && get_exe_dir(exe_dir, sizeof exe_dir)) {
        snprintf(out_dir, cap, "%s", exe_dir);
        return 1;
    }
#if defined(_WIN32)
    {
        char cache_dir[4096];
        if (sl_fs_user_dir(SL_USER_DIR_CACHE, cache_dir, sizeof cache_dir, NULL) == SL_OK &&
            parent_dir(cache_dir, out_dir, cap)) {
            return 1;
        }
    }
#endif
    return sl_fs_user_dir(SL_USER_DIR_DATA, out_dir, cap, NULL) == SL_OK;
}

int preburst_desktop_resolve_package(int portable, const char* disc_override, int allow_prompt, char* out_pkg,
                                     size_t capacity) {
    char exe_dir[4096];
    char target_dir[4096];
    char data_dir[4096];
    char candidate[4096];
    char cache_dir[4096];
    char importer[4096];
    char disc_buf[4096];
    const char* env_pkg = getenv("PREBURST_PACKAGE");

    if (env_pkg && env_pkg[0] && path_is_file(env_pkg)) {
        snprintf(out_pkg, capacity, "%s", env_pkg);
        return 1;
    }

    if (portable && get_exe_dir(exe_dir, sizeof exe_dir)) {
        if (join_path(candidate, sizeof candidate, exe_dir, "preburst.pkg") && path_is_file(candidate)) {
            snprintf(out_pkg, capacity, "%s", candidate);
            return 1;
        }
    }

    if (get_target_package_dir(portable, target_dir, sizeof target_dir)) {
        if (join_path(candidate, sizeof candidate, target_dir, "preburst.pkg") && path_is_file(candidate)) {
            snprintf(out_pkg, capacity, "%s", candidate);
            return 1;
        }
    }

    if (sl_fs_user_dir(SL_USER_DIR_DATA, data_dir, sizeof data_dir, NULL) == SL_OK) {
        if (join_path(candidate, sizeof candidate, data_dir, "preburst.pkg") && path_is_file(candidate)) {
            snprintf(out_pkg, capacity, "%s", candidate);
            return 1;
        }
    }

    if (get_exe_dir(exe_dir, sizeof exe_dir)) {
        if (join_path(candidate, sizeof candidate, exe_dir, "preburst.pkg") && path_is_file(candidate)) {
            snprintf(out_pkg, capacity, "%s", candidate);
            return 1;
        }
#if defined(__APPLE__)
        {
            char contents_dir[4096];
            char res_dir[4096];
            if (parent_dir(exe_dir, contents_dir, sizeof contents_dir) &&
                join_path(res_dir, sizeof res_dir, contents_dir, "Resources") &&
                join_path(candidate, sizeof candidate, res_dir, "preburst.pkg") && path_is_file(candidate)) {
                snprintf(out_pkg, capacity, "%s", candidate);
                return 1;
            }
        }
#endif
    }

    if (!allow_prompt)
        return 0;

    if (!find_importer(importer, sizeof importer)) {
        show_error_dialog("pre:burst",
                          "No preburst.pkg was found and preburst-import is missing, so the disc cannot be imported.");
        return -1;
    }

    if (!get_target_package_dir(portable, target_dir, sizeof target_dir) || !make_dirs_recursive(target_dir)) {
        show_error_dialog("pre:burst", "Could not create the package storage directory.");
        return -1;
    }
    if (!join_path(out_pkg, capacity, target_dir, "preburst.pkg") ||
        !join_path(cache_dir, sizeof cache_dir, target_dir, "import-cache")) {
        show_error_dialog("pre:burst", "Package path is too long.");
        return -1;
    }

    if (disc_override && disc_override[0]) {
        snprintf(disc_buf, sizeof disc_buf, "%s", disc_override);
    } else if (!prompt_iso_path(disc_buf, sizeof disc_buf)) {
        fprintf(stderr,
                "preburst_port: no disc image selected; run with --package <preburst.pkg> or select an ISO/GCM\n");
        return 0;
    }

    if (!make_dirs_recursive(cache_dir)) {
        show_error_dialog("pre:burst", "Could not create the import cache directory.");
        return -1;
    }
    if (!run_importer_process(importer, disc_buf, out_pkg, cache_dir)) {
        show_error_dialog("pre:burst",
                          "Importing the disc failed. Make sure you selected an unmodified USA Phantasy Star Online "
                          "Episode I & II Plus (GPOE8P, revision 2) .iso or .gcm image.");
        return -1;
    }
    if (!path_is_file(out_pkg)) {
        show_error_dialog("pre:burst", "Importer completed, but preburst.pkg was not written.");
        return -1;
    }
    return 1;
}

void preburst_desktop_set_icon(sl_window window) {
#if defined(__DREAMCAST__)
    (void)window;
#else
    (void)sl_window_set_icon(window, PREBURST_ICON_WIDTH, PREBURST_ICON_HEIGHT, preburst_icon_rgba,
                             PREBURST_ICON_WIDTH * 4u);
#endif
}
