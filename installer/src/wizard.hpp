#pragma once
#include <QWizard>
#include <QLineEdit>
#include <QComboBox>
#include <QCheckBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QLabel>
#include "backend/backend.hpp"

class InstallWizard : public QWizard {
    Q_OBJECT
public:
    explicit InstallWizard(QWidget* parent = nullptr);

private slots:
    void onRun();

private:
    QWizardPage* makeWelcome();
    QWizardPage* makeDisk();
    QWizardPage* makeUser();
    QWizardPage* makeDrivers();
    QWizardPage* makeProgress();
    InstallConfig collect() const;

    QComboBox* diskBox_ = nullptr;
    QLineEdit* hostEdit_ = nullptr;
    QLineEdit* userEdit_ = nullptr;
    QLineEdit* nameEdit_ = nullptr;
    QLineEdit* passEdit_ = nullptr;
    QComboBox* driverBox_ = nullptr;
    QComboBox* fsBox_ = nullptr;
    QLabel* driverNote_ = nullptr;
    QCheckBox* desktopBox_ = nullptr;
    QCheckBox* dryRunBox_ = nullptr;
    QPlainTextEdit* log_ = nullptr;
    QProgressBar* bar_ = nullptr;
};
