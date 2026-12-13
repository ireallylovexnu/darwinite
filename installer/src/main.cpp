#include "wizard.hpp"
#include "backend/backend.hpp"

#include <QApplication>
#include <QStringList>
#include <QTextStream>

static GpuDriver parseDriver(const QString& s) {
    QString d = s.toLower();
    if (d == "amd" || d == "amdgpu") return GpuDriver::AmdGpu;
    if (d == "intel" || d == "i915") return GpuDriver::I915;
    if (d == "nouveau") return GpuDriver::Nouveau;
    if (d == "nvidia580" || d == "nvidia" || d == "580") return GpuDriver::Nvidia580;
    return GpuDriver::Auto;
}

static Filesystem parseFs(const QString& s) {
    QString f = s.toLower();
    if (f == "hfs" || f == "hfs+" || f == "hfsplus") return Filesystem::HfsPlus;
    return Filesystem::Apfs;
}

int main(int argc, char** argv) {
    QStringList args;
    for (int i = 1; i < argc; ++i) args << QString::fromUtf8(argv[i]);

    if (args.contains("--plan")) {
        int idx = args.indexOf("--plan");
        QString d = "nvidia580";
        if (idx + 1 < args.size() && !args[idx + 1].startsWith("-")) d = args[idx + 1];
        QString fs = "apfs";
        int fsi = args.indexOf("--fs");
        if (fsi + 1 < args.size() && !args[fsi + 1].startsWith("-")) fs = args[fsi + 1];
        InstallConfig cfg;
        cfg.targetDisk = "/dev/sdX";
        cfg.username = "darwinite";
        cfg.fullName = "Darwinite User";
        cfg.hostname = "darwinite";
        cfg.gpu = parseDriver(d);
        cfg.fs = parseFs(fs);
        cfg.installDesktop = true;
        QTextStream out(stdout);
        out << "Plan for driver: " << Installer::driverLabel(cfg.gpu) << "\n";
        out << "Image flavor:    " << Installer::imageFlavor(cfg.gpu) << "\n";
        out << "Filesystem:      " << Installer::filesystemLabel(cfg.fs) << "\n\n";
        for (const Step& s : Installer::plan(cfg))
            out << (s.destructive ? "[destructive] " : "[safe]        ") << s.title << "\n";
        return 0;
    }

    QApplication app(argc, argv);
    InstallWizard w;
    w.show();
    return app.exec();
}
