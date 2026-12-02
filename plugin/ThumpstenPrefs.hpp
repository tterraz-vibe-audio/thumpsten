/*
 * Thumpsten - preferences of the user, shared by all instances and all projects
 * (not saved with the project): the theme of the interface, the keyboard shown or folded.
 *
 * File: Windows %APPDATA%\Thumpsten\thumpsten.conf, otherwise $XDG_CONFIG_HOME/thumpsten/thumpsten.conf
 * (~/.config/thumpsten/thumpsten.conf).  One "key=value" per line; unknown lines are ignored,
 * a missing or unreadable file gives the defaults.  Only the UI reads and writes it.
 *
 * Copyright (C) 2026 Thumpsten authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef THUMPSTEN_PREFS_HPP_INCLUDED
#define THUMPSTEN_PREFS_HPP_INCLUDED

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#ifdef _WIN32
# include <direct.h>   // _wmkdir (no windows.h: keeps the UI free of its macros)
#else
# include <sys/stat.h>
#endif

namespace ThumpstenPrefs {

enum Theme { kThemeForge = 0, kThemeSteel = 1, kThemeCount };

static const char* const kThemeKeys[kThemeCount] = { "forge", "steel" };

#ifdef _WIN32
typedef std::wstring Path;

// folder of the file, created if needed; empty when there is no place for it
static inline Path folder()
{
    const wchar_t* const appdata = _wgetenv(L"APPDATA");
    if (appdata == nullptr || appdata[0] == L'\0')
        return Path();
    const Path dir = Path(appdata) + L"\\Thumpsten";
    _wmkdir(dir.c_str());   // fails harmlessly if it exists
    return dir;
}

static inline std::FILE* openFile(const char* const mode)
{
    const Path dir = folder();
    if (dir.empty())
        return nullptr;
    const Path file = dir + L"\\thumpsten.conf";
    return _wfopen(file.c_str(), mode[0] == 'w' ? L"wb" : L"rb");
}
#else
typedef std::string Path;

static inline Path folder()
{
    Path base;
    const char* const xdg = std::getenv("XDG_CONFIG_HOME");
    const char* const home = std::getenv("HOME");
    if (xdg != nullptr && xdg[0] == '/')
        base = xdg;
    else if (home != nullptr && home[0] != '\0')
    {
        base = Path(home) + "/.config";
        mkdir(base.c_str(), 0755);
    }
    else
        return Path();
    const Path dir = base + "/thumpsten";
    mkdir(dir.c_str(), 0755);   // fails harmlessly if it exists
    return dir;
}

static inline std::FILE* openFile(const char* const mode)
{
    const Path dir = folder();
    if (dir.empty())
        return nullptr;
    return std::fopen((dir + "/thumpsten.conf").c_str(), mode[0] == 'w' ? "wb" : "rb");
}
#endif

struct Values {
    int theme = kThemeForge;
    bool keyboard = false;   // on-screen keyboard shown
};

// all the preferences (defaults for what the file does not give; the last valid line wins)
static inline Values load()
{
    Values v;
    std::FILE* const f = openFile("r");
    if (f == nullptr)
        return v;
    char line[256];
    while (std::fgets(line, sizeof(line), f) != nullptr)
    {
        line[std::strcspn(line, "\r\n")] = '\0';
        if (std::strncmp(line, "theme=", 6) == 0)
        {
            for (int t = 0; t < kThemeCount; ++t)
                if (std::strcmp(line + 6, kThemeKeys[t]) == 0)
                    v.theme = t;
        }
        else if (std::strcmp(line, "keyboard=1") == 0)
            v.keyboard = true;
        else if (std::strcmp(line, "keyboard=0") == 0)
            v.keyboard = false;
    }
    std::fclose(f);
    return v;
}

// writes all the preferences; false if the file cannot be written (the choice then lasts until
// the window is closed)
static inline bool save(const Values& v)
{
    if (v.theme < 0 || v.theme >= kThemeCount)
        return false;
    std::FILE* const f = openFile("w");
    if (f == nullptr)
        return false;
    const bool ok = std::fprintf(f, "theme=%s\nkeyboard=%d\n", kThemeKeys[v.theme], v.keyboard ? 1 : 0) > 0;
    return std::fclose(f) == 0 && ok;
}

// theme saved by the user (kThemeForge when there is none)
static inline int loadTheme() { return load().theme; }

// saves the theme, the other preferences kept
static inline bool saveTheme(const int theme)
{
    if (theme < 0 || theme >= kThemeCount)
        return false;
    Values v = load();
    v.theme = theme;
    return save(v);
}

// on-screen keyboard shown (false when there is no file)
static inline bool loadKeyboard() { return load().keyboard; }

// saves whether the keyboard is shown, the other preferences kept
static inline bool saveKeyboard(const bool shown)
{
    Values v = load();
    v.keyboard = shown;
    return save(v);
}

}   // namespace ThumpstenPrefs

#endif
