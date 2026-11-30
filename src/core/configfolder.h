#pragma once

#include <QObject>
#include <qqmlintegration.h>

/**
 * The folder d2rloaderrc, the accounts, the game settings and the loot
 * filters are kept in. It stays the same while D2RLoader runs: a folder chosen
 * in the settings is taken by the next start.
 */
class ConfigFolder : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(QString nextPath READ nextPath NOTIFY nextPathChanged)
    Q_PROPERTY(QString notice READ notice NOTIFY nextPathChanged)
    Q_PROPERTY(bool fromCommandLine READ fromCommandLine CONSTANT)
    Q_PROPERTY(bool selectable READ selectable CONSTANT)

public:
    using QObject::QObject;

    /**
     * Decides on the folder and opens the settings in it, so it has to run
     * before the first use of D2RLoaderConfig. \a commandLineFolder, when not
     * empty, is used for this run instead of the folder chosen in the settings.
     */
    static void setup(const QString &commandLineFolder);

    /** The folder in use. */
    static QString path();

    /**
     * The folder used when none was chosen. It also holds the choice itself,
     * and what is cached rather than configured.
     */
    static QString defaultPath();

    static bool fromCommandLine();

    /** False inside the Flatpak, which only reaches its own folder. */
    static bool selectable();

    /** The folder the next start uses. */
    QString nextPath() const;

    /** What the next start does about nextPath(); empty when it is path(). */
    QString notice() const;

    /**
     * Makes \a folder the one the next start uses; an empty one stands for
     * defaultPath(). Returns what went wrong, or nothing.
     */
    Q_INVOKABLE QString choose(const QString &folder);

Q_SIGNALS:
    void nextPathChanged();
};
