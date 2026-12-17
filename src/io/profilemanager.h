#ifndef PROFILEMANAGER_H
#define PROFILEMANAGER_H

#include "appsettings.h"

// Saves and loads settings profiles as JSON files
// and creates the "Default settings" profile.
class ProfileManager
{
public:
    static SerialSessionSettings buildDefaultSettings();

    static QString profilesDirPath();
    static QString defaultProfilePath();
    static void ensureDefaultProfile();
    static bool loadProfileFromFile(const QString &filePath, SerialSessionSettings &outSettings);
    static bool saveProfileToFile(const QString &filePath, const SerialSessionSettings &settings);
    static bool sameProfileContent(const SerialSessionSettings &a, const SerialSessionSettings &b);
};

#endif // PROFILEMANAGER_H
