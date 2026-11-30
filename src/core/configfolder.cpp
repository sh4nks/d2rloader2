#include "configfolder.h"

#include "d2rloaderconfig.h"
#include "logging.h"

#include <KConfig>
#include <KConfigGroup>
#include <KLocalizedString>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

namespace
{
QString s_path;
bool s_fromCommandLine = false;

const QString SettingsFile = QStringLiteral("d2rloaderrc");
// Kept in the Paths group of the d2rloaderrc in the default folder, whichever
// folder is in use.
const char FolderKey[] = "configFolder";
const char CopyFromKey[] = "copyConfigFrom";

QString clean(const QString &folder)
{
    return QDir::cleanPath(QDir(folder).absolutePath());
}

bool samePath(const QString &a, const QString &b)
{
#if defined(Q_OS_WIN)
    return clean(a).compare(clean(b), Qt::CaseInsensitive) == 0;
#else
    return clean(a) == clean(b);
#endif
}

QString defaultSettingsFile()
{
    return QDir(ConfigFolder::defaultPath()).filePath(SettingsFile);
}

/**
 * Up to 0.7.0 the settings file sat next to the d2rloader directory instead
 * of in it.
 */
void moveSettingsFile()
{
    const QDir config(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation));
    const QString previous = config.filePath(SettingsFile);
    const QString current = defaultSettingsFile();
    if (!QFile::exists(previous) || QFile::exists(current)) {
        return;
    }
    if (!config.mkpath(QStringLiteral("d2rloader")) || !QFile::rename(previous, current)) {
        qCWarning(LOG_APP) << "Cannot move" << previous << "to" << current << "- starting with the default settings";
    }
}

// Never replaces a file, so a copy that failed halfway is picked up again.
bool copyFile(const QString &source, const QString &target)
{
    return !QFile::exists(source) || QFile::exists(target) || QFile::copy(source, target);
}

bool copyTree(const QString &source, const QString &target)
{
    const QDir from(source);
    if (!from.exists()) {
        return true;
    }
    if (!QDir().mkpath(target)) {
        return false;
    }
    bool copied = true;
    const QFileInfoList entries = from.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo &entry : entries) {
        const QString destination = QDir(target).filePath(entry.fileName());
        copied &= entry.isDir() ? copyTree(entry.filePath(), destination) : copyFile(entry.filePath(), destination);
    }
    return copied;
}

/**
 * Gives \a folder what \a source holds. The settings file goes last: a folder
 * without one is taken as not copied to yet.
 */
bool copyConfig(const QString &source, const QString &folder)
{
    const QDir from(source);
    const QDir to(folder);
    if (!to.mkpath(QStringLiteral("."))) {
        return false;
    }
    for (const QString &name : {QStringLiteral("accounts.json"), QStringLiteral("launch_sequences.json")}) {
        if (!copyFile(from.filePath(name), to.filePath(name))) {
            return false;
        }
    }
    for (const QString &name : {QStringLiteral("game_settings"), QStringLiteral("loot_filters")}) {
        if (!copyTree(from.filePath(name), to.filePath(name))) {
            return false;
        }
    }
    if (!copyFile(from.filePath(SettingsFile), to.filePath(SettingsFile))) {
        return false;
    }

    KConfig copied(to.filePath(SettingsFile), KConfig::SimpleConfig);
    KConfigGroup paths = copied.group(QStringLiteral("Paths"));
    paths.deleteEntry(FolderKey);
    paths.deleteEntry(CopyFromKey);
    // The wineprefixes are too big to copy, so the ones there are stay in use.
    if (!paths.hasKey("wineprefixPath") && from.exists(QStringLiteral("wineprefixes"))) {
        paths.writePathEntry("wineprefixPath", from.filePath(QStringLiteral("wineprefixes")));
    }
    copied.sync();
    return true;
}

QString chosenFolder()
{
    const QString standard = ConfigFolder::defaultPath();
    KConfig file(defaultSettingsFile(), KConfig::SimpleConfig);
    KConfigGroup pointer = file.group(QStringLiteral("Paths"));
    const QString folder = pointer.readPathEntry(FolderKey, standard);

    const QString source = pointer.readPathEntry(CopyFromKey, QString());
    if (!source.isEmpty()) {
        if (!QFile::exists(QDir(folder).filePath(SettingsFile))) {
            if (!copyConfig(source, folder)) {
                qCWarning(LOG_APP) << "Cannot copy the configuration from" << source << "to" << folder << "- staying with the former";
                return source;
            }
            qCInfo(LOG_APP) << "Copied the configuration from" << source << "to" << folder;
        }
        pointer.deleteEntry(CopyFromKey);
        file.sync();
    }

    if (!QDir().mkpath(folder)) {
        qCWarning(LOG_APP) << "Cannot use the configuration folder" << folder << "- using" << standard;
        return standard;
    }
    return folder;
}
}

void ConfigFolder::setup(const QString &commandLineFolder)
{
    moveSettingsFile();
    s_fromCommandLine = !commandLineFolder.isEmpty();
    s_path = s_fromCommandLine ? clean(commandLineFolder) : chosenFolder();
    qCInfo(LOG_APP) << "The configuration folder is" << s_path;
    D2RLoaderConfig::instance(QDir(s_path).filePath(SettingsFile));
}

QString ConfigFolder::path()
{
    return s_path;
}

QString ConfigFolder::defaultPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/d2rloader");
}

bool ConfigFolder::fromCommandLine()
{
    return s_fromCommandLine;
}

bool ConfigFolder::selectable()
{
    return !QFileInfo::exists(QStringLiteral("/.flatpak-info"));
}

QString ConfigFolder::nextPath() const
{
    if (s_fromCommandLine) {
        return s_path;
    }
    const KConfig file(defaultSettingsFile(), KConfig::SimpleConfig);
    return file.group(QStringLiteral("Paths")).readPathEntry(FolderKey, defaultPath());
}

QString ConfigFolder::notice() const
{
    if (s_fromCommandLine) {
        return i18nc("@info", "Given with --config-dir for this run of D2RLoader.");
    }
    const QString next = nextPath();
    if (samePath(next, s_path)) {
        return {};
    }
    if (QFile::exists(QDir(next).filePath(SettingsFile))) {
        return i18nc("@info", "Used after a restart of D2RLoader, with the settings and accounts that are in this folder already.");
    }
    return i18nc("@info", "Used after a restart of D2RLoader, which copies the settings, accounts, game settings and loot filters to this folder.");
}

QString ConfigFolder::choose(const QString &folder)
{
    const QString target = folder.trimmed().isEmpty() ? defaultPath() : clean(folder.trimmed());
    if (!QDir().mkpath(target)) {
        return i18nc("@info %1 is a folder", "Could not create \"%1\".", target);
    }

    KConfig file(defaultSettingsFile(), KConfig::SimpleConfig);
    KConfigGroup pointer = file.group(QStringLiteral("Paths"));
    if (samePath(target, defaultPath())) {
        pointer.deleteEntry(FolderKey);
    } else {
        pointer.writePathEntry(FolderKey, target);
    }
    if (samePath(target, s_path)) {
        pointer.deleteEntry(CopyFromKey);
    } else {
        pointer.writePathEntry(CopyFromKey, s_path);
    }
    if (!file.sync()) {
        return i18nc("@info %1 is a file", "Could not write \"%1\".", defaultSettingsFile());
    }
    Q_EMIT nextPathChanged();
    return {};
}
