#include "AppSettings.h"

#include <juce_data_structures/juce_data_structures.h>

namespace floodo::brand::AppSettings
{
namespace
{
/* %APPDATA%\Floodos Audio Labs\Opaline.settings (Windows) /
   ~/Library/Application Support/Floodos Audio Labs/... (macOS). */
juce::PropertiesFile& prefs()
{
    static juce::PropertiesFile file ([]()
    {
        juce::PropertiesFile::Options o;
        o.applicationName       = "Opaline";
        o.folderName            = "Floodos Audio Labs";
        o.filenameSuffix        = ".settings";
        o.osxLibrarySubFolder   = "Application Support";
        o.commonToAllUsers      = false;
        o.ignoreCaseOfKeyNames  = true;
        return o;
    }());

    return file;
}
} // namespace

/* ==== Chequeo de actualizaciones ==== */

bool autoUpdateCheck()
{
    return prefs().getBoolValue ("update.autoCheck", true);
}

void setAutoUpdateCheck (bool on)
{
    prefs().setValue ("update.autoCheck", on);
    prefs().saveIfNeeded();
}

juce::String updateCache()
{
    return prefs().getValue ("update.cache", {});
}

void setUpdateCache (const juce::String& json)
{
    prefs().setValue ("update.cache", json);
    prefs().saveIfNeeded();
}

juce::int64 updateLastCheckMs()
{
    return prefs().getValue ("update.lastCheckMs", "0").getLargeIntValue();
}

void setUpdateLastCheckMs (juce::int64 ms)
{
    prefs().setValue ("update.lastCheckMs", juce::String (ms));
    prefs().saveIfNeeded();
}

juce::String skippedVersion()
{
    return prefs().getValue ("update.skippedVersion", {});
}

void setSkippedVersion (const juce::String& v)
{
    prefs().setValue ("update.skippedVersion", v);
    prefs().saveIfNeeded();
}
} // namespace floodo::brand::AppSettings
