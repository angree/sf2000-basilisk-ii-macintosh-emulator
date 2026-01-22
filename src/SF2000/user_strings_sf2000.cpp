/*
 *  user_strings_sf2000.cpp - SF2000-specific localizable strings
 *
 *  Basilisk II (C) 1997-2005 Christian Bauer
 *  SF2000 port (C) 2024
 */

#include "sysdeps.h"
#include "user_strings.h"

// Platform-specific string definitions
user_string_def platform_strings[] = {
    {STR_SF2000_MENU, "Menu"},
    {STR_SF2000_LOADING, "Loading..."},
    {STR_SF2000_NO_ROM_ERR, "No Mac ROM found!"},
    {STR_SF2000_NO_DISK_ERR, "No disk image found!"},
    {-1, NULL}
};

// Common strings from user_strings.cpp
extern user_string_def common_strings[];

/*
 *  Fetch pointer to string, given the string number
 */

const char *GetString(int num)
{
    // First search for platform-specific string
    int i = 0;
    while (platform_strings[i].num >= 0) {
        if (platform_strings[i].num == num)
            return platform_strings[i].str;
        i++;
    }

    // Not found, search for common string
    i = 0;
    while (common_strings[i].num >= 0) {
        if (common_strings[i].num == num)
            return common_strings[i].str;
        i++;
    }
    return NULL;
}
