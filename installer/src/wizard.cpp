#include "wizard.hpp"

#include <QWizardPage>
#include <QVBoxLayout>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QGroupBox>
#include <QPushButton>
#include <QLabel>
#include <QMessageBox>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>

InstallWizard::InstallWizard(QWidget* parent) : QWizard(parent) {
    setWindowTitle("Darwinite Installer");
    resize(680, 520);
    setWizardStyle(QWizard::ModernStyle);
    addPage(makeWelcome());
    addPage(makeDisk());
    addPage(makeUser());
    addPage(makeDrivers());
    addPage(makeProgress());
}

QWizardPage* InstallWizard::makeWelcome() {
    auto* page = new QWizardPage;
    page->setTitle("Welcome to Darwinite");
    auto* lay = new QVBoxLayout(page);
    auto* text = new QLabel(
        "<p><b>Darwinite</b> is a modern Darwin system — not macOS — built on "
        "PureDarwin's open-source XNU kernel.</p>"
        "<p>This installer unpacks a PureDarwin image, installs DPM, the "
        "darwinite-init service manager, the Argon desktop, and the GPU driver "
        "you choose.</p>"
        "<p><b>Warning:</b> the next step erases the target disk. Try a VM or a "
        "spare machine first.</p>");
    text->setWordWrap(true);
    lay->addWidget(text);
    lay->addStretch();
    return page;
}

QWizardPage* InstallWizard::makeDisk() {
    auto* page = new QWizardPage;
    page->setTitle("Choose a disk");
    auto* form = new QFormLayout(page);

    diskBox_ = new QComboBox(page);
    diskBox_->setEditable(true);
    diskBox_->addItem("");
    QDir sysblock("/sys/block");
    for (const QString& name : sysblock.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        if (name.startsWith("loop") || name.startsWith("ram") || name.startsWith("sr"))
            continue;
        diskBox_->addItem("/dev/" + name);
    }
    form->addRow("Target disk:", diskBox_);

    auto* note = new QLabel("Everything on this disk will be destroyed.");
    note->setWordWrap(true);
    form->addRow(note);

    connect(diskBox_, &QComboBox::currentTextChanged, page, [page](const QString&) {
        page->completeChanged();
    });
    return page;
}

QWizardPage* InstallWizard::makeUser() {
    auto* page = new QWizardPage;
    page->setTitle("User and system");
    auto* form = new QFormLayout(page);

    hostEdit_ = new QLineEdit("darwinite", page);
    userEdit_ = new QLineEdit(page);
    nameEdit_ = new QLineEdit(page);
    passEdit_ = new QLineEdit(page);
    passEdit_->setEchoMode(QLineEdit::Password);

    form->addRow("Hostname:", hostEdit_);
    form->addRow("Username:", userEdit_);
    form->addRow("Full name:", nameEdit_);
    form->addRow("Password:", passEdit_);

    connect(userEdit_, &QLineEdit::textChanged, page, [page](const QString&) {
        page->completeChanged();
    });
    return page;
}

QWizardPage* InstallWizard::makeDrivers() {
    auto* page = new QWizardPage;
    page->setTitle("Graphics driver");
    auto* lay = new QVBoxLayout(page);
    auto* form = new QFormLayout;

    driverBox_ = new QComboBox(page);
    driverBox_->addItem(Installer::driverLabel(GpuDriver::Auto), int(GpuDriver::Auto));
    driverBox_->addItem(Installer::driverLabel(GpuDriver::AmdGpu), int(GpuDriver::AmdGpu));
    driverBox_->addItem(Installer::driverLabel(GpuDriver::I915), int(GpuDriver::I915));
    driverBox_->addItem(Installer::driverLabel(GpuDriver::Nouveau), int(GpuDriver::Nouveau));
    driverBox_->addItem(Installer::driverLabel(GpuDriver::Nvidia580), int(GpuDriver::Nvidia580));
    form->addRow("Driver:", driverBox_);

    driverNote_ = new QLabel(page);
    driverNote_->setWordWrap(true);
    form->addRow(driverNote_);

    fsBox_ = new QComboBox(page);
    fsBox_->addItem(Installer::filesystemLabel(Filesystem::Apfs), int(Filesystem::Apfs));
    fsBox_->addItem(Installer::filesystemLabel(Filesystem::HfsPlus), int(Filesystem::HfsPlus));
    form->addRow("Root filesystem:", fsBox_);

    lay->addLayout(form);

    desktopBox_ = new QCheckBox("Install the Argon desktop (Wayland) and Xorg", page);
    desktopBox_->setChecked(true);
    lay->addWidget(desktopBox_);
    lay->addStretch();

    auto update = [this]() {
        GpuDriver d = GpuDriver(driverBox_->currentData().toInt());
        if (Installer::requiresMaxwellPascalVolta(d)) {
            driverNote_->setText(
                "Uses PureDarwin image-nvidia with NVIDIA's 580 driver. "
                "Requires a Maxwell, Pascal or Volta GPU.");
        } else if (d == GpuDriver::Auto) {
            driverNote_->setText(
                "Detects at boot. amdgpu, i915 and nouveau all run through "
                "fbsdkpi + drm-kmod; falls back to the firmware framebuffer.");
        } else {
            driverNote_->setText(
                "Installs the drm-kmod driver for this GPU on top of image-default.");
        }
    };
    connect(driverBox_, &QComboBox::currentIndexChanged, this, [update](int) { update(); });
    update();
    return page;
}

QWizardPage* InstallWizard::makeProgress() {
    auto* page = new QWizardPage;
    page->setTitle("Install");
    auto* lay = new QVBoxLayout(page);

    dryRunBox_ = new QCheckBox("Dry run (preview steps, change nothing)", page);
    dryRunBox_->setChecked(true);
    lay->addWidget(dryRunBox_);

    auto* runBtn = new QPushButton("Start", page);
    lay->addWidget(runBtn);

    bar_ = new QProgressBar(page);
    bar_->setRange(0, 1);
    bar_->setValue(0);
    lay->addWidget(bar_);

    log_ = new QPlainTextEdit(page);
    log_->setReadOnly(true);
    lay->addWidget(log_);

    connect(runBtn, &QPushButton::clicked, this, &InstallWizard::onRun);
    return page;
}

InstallConfig InstallWizard::collect() const {
    InstallConfig cfg;
    cfg.targetDisk = diskBox_->currentText().trimmed();
    cfg.hostname = hostEdit_->text().trimmed();
    cfg.username = userEdit_->text().trimmed();
    cfg.fullName = nameEdit_->text().trimmed();
    cfg.password = passEdit_->text();
    cfg.gpu = GpuDriver(driverBox_->currentData().toInt());
    cfg.fs = Filesystem(fsBox_->currentData().toInt());
    cfg.installDesktop = desktopBox_->isChecked();
    return cfg;
}

void InstallWizard::onRun() {
    InstallConfig cfg = collect();
    const bool simulate = dryRunBox_->isChecked();
    const QList<Step> steps = Installer::plan(cfg);
    bar_->setRange(0, steps.size());
    bar_->setValue(0);
    log_->clear();
    log_->appendPlainText(QString("Driver: %1").arg(Installer::driverLabel(cfg.gpu)));
    log_->appendPlainText(QString("Image:  %1").arg(Installer::imageFlavor(cfg.gpu)));
    log_->appendPlainText(QString("Root FS: %1").arg(Installer::filesystemLabel(cfg.fs)));
    log_->appendPlainText(QString("Disk:   %1").arg(cfg.targetDisk));
    log_->appendPlainText(simulate ? "=== DRY RUN ===" : "=== INSTALLING ===");

    QString error;
    bool ok = Installer::run(cfg, simulate,
        [this](int i, const QString& msg) {
            log_->appendPlainText(msg);
            bar_->setValue(i);
            QCoreApplication::processEvents();
        }, error);

    if (ok) {
        bar_->setValue(steps.size());
        QMessageBox::information(this, "Darwinite",
            simulate ? "Dry run finished. Uncheck dry run to install."
                     : "Install finished. Reboot into Darwinite.");
    } else {
        log_->appendPlainText("ERROR: " + error);
        QMessageBox::critical(this, "Darwinite", error);
    }
}
