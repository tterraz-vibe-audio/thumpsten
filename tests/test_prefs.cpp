/*
 * Thumpsten - tests of the preferences file (theme of the interface, on-screen keyboard).
 * Run with HOME / XDG_CONFIG_HOME (Linux) or APPDATA (Windows) pointing to an empty folder.
 *
 * Copyright (C) 2026 Thumpsten authors
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "ThumpstenPrefs.hpp"

#include <cstdio>

using namespace ThumpstenPrefs;

static int failures = 0;

static void check(const bool ok, const char* const what)
{
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        ++failures;
}

int main()
{
    check(loadTheme() == kThemeForge, "no file: Forge");
    check(saveTheme(kThemeSteel), "save Steel");
    check(loadTheme() == kThemeSteel, "read back Steel");
    check(saveTheme(kThemeForge) && loadTheme() == kThemeForge, "save and read back Forge");
    check(!saveTheme(kThemeCount), "invalid theme refused");

    // unknown keys and values are ignored, the last valid line wins
    std::FILE* const f = openFile("w");
    check(f != nullptr, "open for writing");
    if (f != nullptr)
    {
        std::fputs("# comment\r\nvolume=11\r\ntheme=steel\r\ntheme=purple\r\n", f);
        std::fclose(f);
    }
    check(loadTheme() == kThemeSteel, "unknown lines ignored (CRLF)");

    // keyboard: folded by default, each preference kept when the other is saved
    check(!loadKeyboard(), "no keyboard line: folded");
    check(saveKeyboard(true) && loadKeyboard(), "save and read back keyboard shown");
    check(loadTheme() == kThemeSteel, "theme kept when the keyboard is saved");
    check(saveTheme(kThemeForge) && loadKeyboard(), "keyboard kept when the theme is saved");
    check(saveKeyboard(false) && !loadKeyboard() && loadTheme() == kThemeForge, "save keyboard folded");

    std::printf("%s\n", failures == 0 ? "all prefs tests passed" : "PREFS TESTS FAILED");
    return failures == 0 ? 0 : 1;
}
