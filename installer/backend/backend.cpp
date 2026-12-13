#include "backend.hpp"

#include <QProcess>
#include <QFileInfo>
#include <QChar>

namespace {
const QString kIsoBase = "/run/darwinite/iso";
const QString kRoot = "/mnt/darwinite";

QString partName(const QString& disk, int n) {
    if (!disk.isEmpty() && disk.back().isDigit())
        return disk + "p" + QString::number(n);
    return disk + QString::number(n);
}
}

QString Installer::driverLabel(GpuDriver d) {
    switch (d) {
        case GpuDriver::AmdGpu:   return "AMD — amdgpu (drm-kmod)";
        case GpuDriver::I915:     return "Intel — i915 (drm-kmod)";
        case GpuDriver::Nouveau:  return "NVIDIA — nouveau (drm-kmod)";
        case GpuDriver::Nvidia580:return "NVIDIA 580 (proprietary, PDNVLoader)";
        default:                  return "Auto-detect (firmware framebuffer fallback)";
    }
}

QString Installer::imageFlavor(GpuDriver d) {
    switch (d) {
        case GpuDriver::Nvidia580: return "nvidia";
        default:                   return "default";
    }
}

QString Installer::filesystemLabel(Filesystem f) {
    switch (f) {
        case Filesystem::HfsPlus: return "HFS+";
        default:                  return "APFS";
    }
}

QStringList Installer::dpmPackages(GpuDriver d) {
    switch (d) {
        case GpuDriver::AmdGpu:    return {"gpu-amdgpu"};
        case GpuDriver::I915:      return {"gpu-i915"};
        case GpuDriver::Nouveau:   return {"gpu-nouveau"};
        case GpuDriver::Nvidia580: return {"nvidia-580"};
        default:                   return {};
    }
}

bool Installer::requiresMaxwellPascalVolta(GpuDriver d) {
    return d == GpuDriver::Nvidia580;
}

QList<Step> Installer::plan(const InstallConfig& cfg) {
    QList<Step> s;
    const QString disk = cfg.targetDisk;
    const QString esp = partName(disk, 1);
    const QString root = partName(disk, 2);
    const QString isoBin = kIsoBase + "/bin";
    const QString dpm = isoBin + "/dpm";
    const QString repo = kIsoBase + "/repo/index.toml";
    const QString rootType = cfg.fs == Filesystem::HfsPlus ? "af00" : "af0a";
    const QString fsLabel = filesystemLabel(cfg.fs);

    s.append({"Wipe partition table", "sgdisk", {"--zap-all", disk}, true});
    s.append({"Create EFI + root partitions", "sgdisk",
              {"-n", "1:0:+512M", "-t", "1:ef00",
               "-n", "2:0:0", "-t", "2:" + rootType, disk}, true});
    s.append({"Format EFI (FAT32)", "sh",
              {"-c", "newfs_msdos -F 32 -v EFI " + esp + " 2>/dev/null || mkfs.vfat -F 32 -n EFI " + esp}, true});
    if (cfg.fs == Filesystem::HfsPlus) {
        s.append({"Format root (HFS+)", "sh",
                  {"-c", "newfs_hfs -v Darwinite " + root + " 2>/dev/null || mkfs.hfsplus -L Darwinite " + root}, true});
    } else {
        s.append({"Format root (APFS)", "sh",
                  {"-c", "newfs_apfs -v Darwinite " + root + " 2>/dev/null || mkfs.apfs -L Darwinite " + root}, true});
    }
    if (cfg.fs == Filesystem::HfsPlus) {
        s.append({"Mount root (HFS+)", "sh",
                  {"-c", "mount_hfs " + root + " " + kRoot + " 2>/dev/null || mount -t hfsplus " + root + " " + kRoot}, false});
    } else {
        s.append({"Mount root (APFS)", "sh",
                  {"-c", "mount_apfs " + root + " " + kRoot + " 2>/dev/null || mount -t apfs " + root + " " + kRoot}, false});
    }
    s.append({"Mount ESP", "sh", {"-c",
              "mkdir -p " + kRoot + "/boot/efi && (mount_msdos " + esp + " " + kRoot + "/boot/efi 2>/dev/null || mount -t msdos " + esp + " " + kRoot + "/boot/efi 2>/dev/null || mount " + esp + " " + kRoot + "/boot/efi)"}, false});
    s.append({"Update package index", "env",
              {"DPM_DPAC=" + isoBin + "/dpac", dpm, "--repo", repo, "--root", kRoot, "update"}, false});
    s.append({"Install Darwinite base system", "env",
              {"DPM_DPAC=" + isoBin + "/dpac", dpm, "--repo", repo, "--root", kRoot, "install", "darwinite-base"}, false});
    s.append({"Install DPM", "cp", {isoBin + "/dpm", kRoot + "/usr/bin/dpm"}, false});
    s.append({"Link DPM command", "sh",
              {"-c", "ln -sf dpm " + kRoot + "/usr/bin/DPM"}, false});
    s.append({"Install dpac", "cp", {isoBin + "/dpac", kRoot + "/usr/bin/dpac"}, false});
    s.append({"Install init", "cp", {isoBin + "/darwinite-init", kRoot + "/sbin/darwinite-init"}, false});
    s.append({"Install rEFInd", "env",
              {"DPM_DPAC=" + isoBin + "/dpac", dpm, "--repo", repo, "--root", kRoot, "install", "refind"}, false});
    s.append({"Install bootloader", isoBin + "/darwinite-bootctl",
              {"install", "--esp", kRoot + "/boot/efi", "--root", kRoot, "--root-device", root, "--fs", fsLabel.toLower(), "--bootloader", "refind"}, false});
    s.append({"Configure hostname and user", isoBin + "/darwinite-config",
              {"--root", kRoot, "--hostname", cfg.hostname,
               "--user", cfg.username, "--fullname", cfg.fullName,
               "--fs", fsLabel.toLower(), "--root-device", root}, false});

    if (cfg.installDesktop) {
        s.append({"Install Argon desktop", "env",
                  {"DPM_DPAC=" + isoBin + "/dpac", dpm, "--repo", repo, "--root", kRoot, "install", "argon-desktop"}, false});
        s.append({"Install Xorg", "env",
                  {"DPM_DPAC=" + isoBin + "/dpac", dpm, "--repo", repo, "--root", kRoot, "install", "xorg-server", "mesa"}, false});
    }

    for (const QString& pkg : dpmPackages(cfg.gpu)) {
        s.append({"Install GPU driver " + pkg, "env",
                  {"DPM_DPAC=" + isoBin + "/dpac", dpm, "--repo", repo, "--root", kRoot, "install", pkg}, false});
    }

    s.append({"Flush filesystems", "sync", {}, false});
    s.append({"Unmount ESP", "umount", {kRoot + "/boot/efi"}, false});
    s.append({"Unmount root", "umount", {kRoot}, false});
    return s;
}

bool Installer::run(const InstallConfig& cfg, bool simulate,
                    const std::function<void(int, const QString&)>& progress,
                    QString& error) {
    if (cfg.targetDisk.trimmed().isEmpty()) {
        error = "No target disk selected.";
        return false;
    }
    const QList<Step> steps = plan(cfg);
    int i = 0;
    for (const Step& st : steps) {
        QString tag = (simulate ? "[dry-run] " : "") + st.title;
        progress(i, tag);
        if (!simulate) {
            QProcess p;
            p.start(st.program, st.args);
            if (!p.waitForStarted(15000)) {
                error = QString("Could not start '%1' for step: %2").arg(st.program, st.title);
                return false;
            }
            p.waitForFinished(-1);
            if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
                error = QString("Step failed: %1\n%2").arg(st.title,
                          QString::fromUtf8(p.readAllStandardError()));
                return false;
            }
        }
        ++i;
    }
    progress(steps.size(), simulate ? "Dry run complete." : "Install complete.");
    return true;
}
