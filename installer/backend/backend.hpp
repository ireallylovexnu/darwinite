#pragma once
#include <QString>
#include <QStringList>
#include <QList>
#include <functional>

enum class GpuDriver { Auto, AmdGpu, I915, Nouveau, Nvidia580 };
enum class Filesystem { Apfs, HfsPlus };

struct InstallConfig {
    QString targetDisk;
    QString hostname = "darwinite";
    QString username;
    QString fullName;
    QString password;
    GpuDriver gpu = GpuDriver::Auto;
    Filesystem fs = Filesystem::Apfs;
    bool installDesktop = true;
};

struct Step {
    QString title;
    QString program;
    QStringList args;
    bool destructive = false;
};

class Installer {
public:
    static QString driverLabel(GpuDriver d);
    static QString imageFlavor(GpuDriver d);
    static QString filesystemLabel(Filesystem f);
    static QStringList dpmPackages(GpuDriver d);
    static bool requiresMaxwellPascalVolta(GpuDriver d);
    static QList<Step> plan(const InstallConfig& cfg);
    static bool run(const InstallConfig& cfg, bool simulate,
                    const std::function<void(int, const QString&)>& progress,
                    QString& error);
};
