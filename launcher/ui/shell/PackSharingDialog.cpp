// SPDX-License-Identifier: GPL-3.0-only
#include "PackSharingDialog.h"

#include <QButtonGroup>
#include <QBuffer>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QEvent>
#include <QFont>
#include <QFontDatabase>
#include <QFileDialog>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QImageReader>
#include <QLinearGradient>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPixmap>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QScreen>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>

#include "sharing/PackSharingController.h"
#include "ui/motion/HoverGlowCard.h"
#include "ui/motion/SmoothPageHost.h"
#include "ui/shell/DwmTitleBar.h"
#include "ui/themes/FaustIcons.h"

namespace {
QColor valid(const QColor& color, const char* fallback)
{
    return color.isValid() ? color : QColor(QString::fromLatin1(fallback));
}

QString safeTooltip(const QString& text)
{
    return QStringLiteral("<qt>%1</qt>").arg(QString(text).toHtmlEscaped().replace(QLatin1Char('\n'), QStringLiteral("<br>")));
}

QLabel* label(const QString& text, const char* role, QWidget* parent)
{
    auto* result = new QLabel(text, parent);
    result->setTextFormat(Qt::PlainText);
    result->setProperty("role", QString::fromLatin1(role));
    result->setWordWrap(true);
    return result;
}

QPushButton* button(const QString& text, const char* name, QWidget* parent, bool primary = false)
{
    auto* result = new QPushButton(text, parent);
    result->setObjectName(QString::fromLatin1(name));
    result->setProperty("primary", primary);
    result->setCursor(Qt::PointingHandCursor);
    result->setAutoDefault(false);
    result->setMinimumHeight(36);
    return result;
}

HoverGlowCard* panel(QWidget* parent, const DesignTokens& tokens)
{
    auto* result = new HoverGlowCard(parent);
    result->setClickable(false);
    result->setCornerRadiusOverride(14);
    result->applyDesignTokens(tokens);
    return result;
}

QWidget* scrollPage(QWidget* parent, QWidget** content, QVBoxLayout** layout)
{
    auto* area = new QScrollArea(parent);
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    area->setStyleSheet(QStringLiteral("QScrollArea { background: transparent; border: none; }"));
    *content = new QWidget(area);
    (*content)->setObjectName(QStringLiteral("PackPageContent"));
    (*content)->setAutoFillBackground(false);
    *layout = new QVBoxLayout(*content);
    (*layout)->setContentsMargins(1, 6, 9, 5);
    (*layout)->setSpacing(14);
    area->setWidget(*content);
    return area;
}

void populateChanges(QListWidget* list, const QStringList& changes, const QString& emptyText)
{
    list->clear();
    if (changes.isEmpty()) {
        auto* item = new QListWidgetItem(emptyText, list);
        item->setFlags(Qt::NoItemFlags);
    } else {
        for (const auto& change : changes) {
            auto* item = new QListWidgetItem(change, list);
            item->setToolTip(safeTooltip(change));
        }
    }
}

QString byteLabel(qint64 bytes)
{
    const double size = static_cast<double>(std::max<qint64>(0, bytes));
    if (size >= 1024.0 * 1024.0 * 1024.0)
        return QObject::tr("%1 GiB").arg(size / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
    if (size >= 1024.0 * 1024.0)
        return QObject::tr("%1 MiB").arg(size / (1024.0 * 1024.0), 0, 'f', 1);
    if (size >= 1024.0)
        return QObject::tr("%1 KiB").arg(size / 1024.0, 0, 'f', 1);
    return QObject::tr("%1 bytes").arg(bytes);
}

class PackMark final : public QWidget {
   public:
    explicit PackMark(QWidget* parent) : QWidget(parent) { setFixedSize(58, 58); }
    void setTokens(const DesignTokens& tokens) { m_tokens = tokens; update(); }
   protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF box = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        QLinearGradient gradient(box.topLeft(), box.bottomRight());
        gradient.setColorAt(0.0, m_tokens.accent);
        gradient.setColorAt(1.0, m_tokens.accent2);
        painter.setBrush(gradient);
        painter.setPen(QPen(QColor(255, 255, 255, 65), 1.0));
        painter.drawRoundedRect(box, 17, 17);
        FaustIcons::render(&painter, QRectF(14, 14, 30, 30), FaustIcons::Icon::Layers,
            valid(m_tokens.accentText, "#04251C"), 1.8);
    }
   private:
    DesignTokens m_tokens;
};
}

PackSharingDialog::PackSharingDialog(MinecraftInstance* selectedInstance, QWidget* parent) : QDialog(parent)
{
    setObjectName(QStringLiteral("PackSharingDialog"));
    setWindowTitle(tr("Pack invitations"));
    setModal(true);
    setMinimumSize(740, 610);
    QSize size(980, 780);
    if (const auto* screen = parent ? parent->screen() : QGuiApplication::primaryScreen()) {
        size = size.boundedTo(screen->availableGeometry().size() - QSize(48, 48));
    }
    resize(size.expandedTo(minimumSize()));
    m_tokens = DesignTokens::current();
    m_controller = new PackSharingController(selectedInstance, this);
    m_controller->setObjectName(QStringLiteral("PackSharingController"));

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(24, 22, 24, 18);
    root->setSpacing(14);
    auto* header = new QHBoxLayout;
    header->setSpacing(15);
    auto* mark = new PackMark(this);
    mark->setObjectName(QStringLiteral("PackSharingMark"));
    header->addWidget(mark);
    auto* heading = new QVBoxLayout;
    heading->setSpacing(3);
    heading->addWidget(label(tr("FAUST / PACK SHARING"), "eyebrow", this));
    heading->addWidget(label(tr("Your pack. One invitation."), "heading", this));
    heading->addWidget(label(tr("Publish a version, share its code, and keep updates reversible."), "muted", this));
    header->addLayout(heading, 1);
    auto* publicBadge = label(tr("PUBLIC PACKS"), "badge", this);
    publicBadge->setAlignment(Qt::AlignCenter);
    publicBadge->setWordWrap(false);
    header->addWidget(publicBadge, 0, Qt::AlignTop);
    root->addLayout(header);

    auto* navigation = new QHBoxLayout;
    navigation->setSpacing(7);
    m_navigation = new QButtonGroup(this);
    m_navigation->setExclusive(true);
    const QString names[] = { tr("Install by code"), tr("Publish a pack"), tr("Updates && rollback") };
    const char* objects[] = { "PackInstallTab", "PackPublishTab", "PackManageTab" };
    for (int i = 0; i < 3; ++i) {
        auto* tab = button(names[i], objects[i], this);
        tab->setCheckable(true);
        tab->setProperty("navigation", true);
        m_navigation->addButton(tab, i);
        navigation->addWidget(tab, 1);
    }
    root->addLayout(navigation);
    m_pages = new SmoothPageHost(this);
    m_pages->setObjectName(QStringLiteral("PackSharingPages"));
    m_pages->addPage(createInstallPage());
    m_pages->addPage(createPublishPage());
    m_pages->addPage(createManagePage());
    m_pages->setCurrentIndex(0, false);
    m_navigation->button(0)->setChecked(true);
    root->addWidget(m_pages, 1);
    connect(m_navigation, &QButtonGroup::idClicked, this, [this](int index) { m_pages->setCurrentIndex(index, true); });

    m_resultRow = new QWidget(this);
    m_resultRow->setObjectName(QStringLiteral("PackPublishedInvitationRow"));
    auto* resultRow = new QHBoxLayout(m_resultRow);
    resultRow->setContentsMargins(0, 0, 0, 0);
    resultRow->addWidget(label(tr("Invitation"), "muted", m_resultRow));
    m_resultCode = new QLineEdit(m_resultRow);
    m_resultCode->setObjectName(QStringLiteral("PackResultCode"));
    m_resultCode->setReadOnly(true);
    m_resultCode->setPlaceholderText(tr("Your published code appears here"));
    resultRow->addWidget(m_resultCode, 1);
    m_copyResult = button(tr("Copy code"), "PackCopyResultButton", m_resultRow);
    resultRow->addWidget(m_copyResult);
    connect(m_copyResult, &QPushButton::clicked, this, [this] {
        if (!m_resultCode->text().isEmpty()) {
            QGuiApplication::clipboard()->setText(m_resultCode->text());
            showStatus(tr("Invitation copied."));
        }
    });
    root->addWidget(m_resultRow);
    m_resultRow->hide();
    m_progress = new QProgressBar(this);
    m_progress->setObjectName(QStringLiteral("PackOperationProgress"));
    m_progress->setRange(0, 100);
    m_progress->setTextVisible(false);
    m_progress->setFixedHeight(4);
    m_progress->hide();
    root->addWidget(m_progress);
    auto* footer = new QHBoxLayout;
    m_status = label(tr("Enter an invitation code to preview a pack."), "muted", this);
    m_status->setObjectName(QStringLiteral("PackOperationStatus"));
    m_status->setMinimumHeight(32);
    m_status->setMaximumHeight(64);
    footer->addWidget(m_status, 1);
    m_cancel = button(tr("Cancel operation"), "PackCancelOperationButton", this);
    m_cancel->hide();
    footer->addWidget(m_cancel);
    auto* close = button(tr("Close"), "PackCloseButton", this);
    footer->addWidget(close);
    root->addLayout(footer);
    connect(close, &QPushButton::clicked, this, &PackSharingDialog::reject);
    connect(m_cancel, &QPushButton::clicked, m_controller, &PackSharingController::cancel);
    connect(m_controller, &PackSharingController::busyChanged, this, &PackSharingDialog::setBusy);
    connect(m_controller, &PackSharingController::statusChanged, this, [this](const QString& message) { showStatus(message); });
    connect(m_controller, &PackSharingController::errorOccurred, this, [this](const QString& message) { showStatus(message, true); });
    connect(m_controller, &PackSharingController::progressChanged, this, [this](int percent) {
        if (percent < 0) {
            m_progress->setRange(0, 0);
        } else {
            m_progress->setRange(0, 100);
            m_progress->setValue(std::clamp(percent, 0, 100));
        }
    });
    connect(m_controller, &PackSharingController::previewReady, this, &PackSharingDialog::showPreview);
    connect(m_controller, &PackSharingController::completed, this, [this](const QString& message, const QString& code) {
        if (!code.isEmpty()) {
            m_lastCode = code;
            m_resultCode->setText(code);
        }
        m_token->clear();
        m_showToken->setChecked(false);
        m_canUpdate = false;
        refreshLocalInfo();
        showStatus(message);
    });
    refreshLocalInfo();
    applyDesignTokens(m_tokens);
}

PackSharingDialog::~PackSharingDialog()
{
    if (m_token) {
        m_token->clear();
    }
}

QWidget* PackSharingDialog::createInstallPage()
{
    QWidget* content = nullptr;
    QVBoxLayout* layout = nullptr;
    auto* page = scrollPage(m_pages, &content, &layout);
    auto* codePanel = panel(content, m_tokens);
    auto* codeLayout = new QVBoxLayout(codePanel);
    codeLayout->setContentsMargins(18, 16, 18, 16);
    codeLayout->addWidget(label(tr("INVITATION CODE"), "eyebrow", codePanel));
    auto* row = new QHBoxLayout;
    m_code = new QLineEdit(codePanel);
    m_code->setObjectName(QStringLiteral("PackInvitationCode"));
    m_code->setAccessibleName(tr("Invitation code"));
    m_code->setMaxLength(96);
    m_code->setPlaceholderText(QStringLiteral("FAUST-REPOSITORY-PACKCODE"));
    m_code->setClearButtonEnabled(true);
    row->addWidget(m_code, 1);
    m_inspect = button(tr("Preview pack"), "PackInspectButton", codePanel, true);
    row->addWidget(m_inspect);
    codeLayout->addLayout(row);
    codeLayout->addWidget(label(tr("See the version, file list and changes before installing."), "muted", codePanel));
    layout->addWidget(codePanel);

    auto* preview = panel(content, m_tokens);
    preview->setObjectName(QStringLiteral("PackPreviewCard"));
    auto* previewLayout = new QVBoxLayout(preview);
    previewLayout->setContentsMargins(20, 17, 20, 17);
    previewLayout->setSpacing(9);
    auto* previewHeading = new QHBoxLayout;
    m_previewCover = new QLabel(preview);
    m_previewCover->setObjectName(QStringLiteral("PackPreviewCover"));
    m_previewCover->setFixedSize(72, 72);
    m_previewCover->setAlignment(Qt::AlignCenter);
    m_previewCover->setTextFormat(Qt::PlainText);
    m_previewCover->hide();
    previewHeading->addWidget(m_previewCover);
    m_previewTitle = label(tr("A shared pack, ready to discover"), "section", preview);
    m_previewTitle->setObjectName(QStringLiteral("PackPreviewTitle"));
    previewHeading->addWidget(m_previewTitle, 1);
    previewLayout->addLayout(previewHeading);
    m_previewDescription = label(tr("Paste a code above to load its published description."), "muted", preview);
    m_previewDescription->setObjectName(QStringLiteral("PackPreviewDescription"));
    m_previewDescription->setMaximumHeight(84);
    previewLayout->addWidget(m_previewDescription);
    m_previewMeta = label(tr("Minecraft · revision · files · download size"), "badge", preview);
    m_previewMeta->setObjectName(QStringLiteral("PackPreviewMetadata"));
    previewLayout->addWidget(m_previewMeta);
    m_previewComponents = label(QString(), "muted", preview);
    m_previewComponents->setObjectName(QStringLiteral("PackPreviewComponents"));
    m_previewComponents->hide();
    previewLayout->addWidget(m_previewComponents);
    m_installChanges = new QListWidget(preview);
    m_installChanges->setObjectName(QStringLiteral("PackInstallChanges"));
    m_installChanges->setSelectionMode(QAbstractItemView::NoSelection);
    m_installChanges->setMinimumHeight(85);
    m_installChanges->setMaximumHeight(155);
    populateChanges(m_installChanges, {}, tr("A preview will show the pack's managed files."));
    previewLayout->addWidget(m_installChanges);
    layout->addWidget(preview);

    auto* installRow = new QHBoxLayout;
    m_instanceName = new QLineEdit(content);
    m_instanceName->setObjectName(QStringLiteral("PackInstallInstanceName"));
    m_instanceName->setAccessibleName(tr("Name for the new instance"));
    m_instanceName->setPlaceholderText(tr("Name for the new instance"));
    m_instanceName->setMaxLength(128);
    installRow->addWidget(m_instanceName, 1);
    m_install = button(tr("Install pack"), "PackInstallButton", content, true);
    installRow->addWidget(m_install);
    layout->addLayout(installRow);
    layout->addWidget(label(tr("A new instance is created. Your account, Java path and memory preferences stay local."), "muted", content));
    layout->addStretch(1);
    m_inputs << m_code << m_instanceName;
    connect(m_code, &QLineEdit::textChanged, this, [this] {
        m_canInstall = false;
        m_canUpdate = false;
        updateControls();
    });
    connect(m_instanceName, &QLineEdit::textChanged, this, [this] { updateControls(); });
    const auto inspect = [this] {
        if (!m_busy && !m_code->text().trimmed().isEmpty()) {
            m_canInstall = false;
            m_canUpdate = false;
            updateControls();
            m_controller->inspectCode(m_code->text().trimmed().toUpper());
        }
    };
    connect(m_inspect, &QPushButton::clicked, this, inspect);
    connect(m_code, &QLineEdit::returnPressed, this, inspect);
    connect(m_install, &QPushButton::clicked, this, [this] {
        if (!m_busy && m_canInstall && !m_instanceName->text().trimmed().isEmpty()) {
            m_controller->installPack(m_instanceName->text().trimmed());
        }
    });
    return page;
}

QWidget* PackSharingDialog::createPublishPage()
{
    QWidget* content = nullptr;
    QVBoxLayout* layout = nullptr;
    auto* page = scrollPage(m_pages, &content, &layout);
    auto* source = panel(content, m_tokens);
    auto* sourceLayout = new QVBoxLayout(source);
    sourceLayout->setContentsMargins(18, 14, 18, 14);
    sourceLayout->setSpacing(4);
    sourceLayout->addWidget(label(tr("SELECTED INSTANCE"), "eyebrow", source));
    m_sourceInstance = label(QString(), "section", source);
    m_sourceInstance->setObjectName(QStringLiteral("PackPublishSourceName"));
    m_sourceHint = label(QString(), "muted", source);
    sourceLayout->addWidget(m_sourceInstance);
    sourceLayout->addWidget(m_sourceHint);
    layout->addWidget(source);

    auto* columns = new QHBoxLayout;
    columns->setSpacing(14);
    auto* details = panel(content, m_tokens);
    auto* detailLayout = new QVBoxLayout(details);
    detailLayout->setContentsMargins(18, 16, 18, 16);
    detailLayout->setSpacing(7);
    detailLayout->addWidget(label(tr("PACK DETAILS"), "eyebrow", details));
    m_publishTitle = new QLineEdit(details);
    m_publishTitle->setObjectName(QStringLiteral("PackPublishTitle"));
    m_publishTitle->setAccessibleName(tr("Pack title"));
    m_publishTitle->setMaxLength(128);
    m_publishTitle->setPlaceholderText(tr("Pack title"));
    detailLayout->addWidget(m_publishTitle);
    m_description = new QPlainTextEdit(details);
    m_description->setObjectName(QStringLiteral("PackPublishDescription"));
    m_description->setPlaceholderText(tr("What should your friends know about this version?"));
    m_description->setMinimumHeight(78);
    m_description->setMaximumHeight(100);
    detailLayout->addWidget(m_description);
    auto* coverRow = new QHBoxLayout;
    m_coverFile = new QLineEdit(details);
    m_coverFile->setObjectName(QStringLiteral("PackPublishCoverFile"));
    m_coverFile->setAccessibleName(tr("Optional pack cover image"));
    m_coverFile->setReadOnly(true);
    m_coverFile->setPlaceholderText(tr("Optional PNG or JPEG cover"));
    coverRow->addWidget(m_coverFile, 1);
    m_chooseCover = button(tr("Choose…"), "PackChooseCoverButton", details);
    m_clearCover = button(tr("Clear"), "PackClearCoverButton", details);
    coverRow->addWidget(m_chooseCover);
    coverRow->addWidget(m_clearCover);
    detailLayout->addLayout(coverRow);
    connect(m_chooseCover, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(this, tr("Choose pack cover"), QString(),
            tr("PNG or JPEG images (*.png *.jpg *.jpeg)"));
        if (!path.isEmpty()) {
            m_coverFile->setText(path);
        }
    });
    connect(m_clearCover, &QPushButton::clicked, m_coverFile, &QLineEdit::clear);
    m_serverAddress = new QLineEdit(details);
    m_serverAddress->setObjectName(QStringLiteral("PackPublishServerAddress"));
    m_serverAddress->setAccessibleName(tr("Optional Minecraft server address"));
    m_serverAddress->setMaxLength(255);
    m_serverAddress->setPlaceholderText(tr("Optional server address, for example play.example.org"));
    detailLayout->addWidget(m_serverAddress);
    detailLayout->addWidget(label(tr("PUBLIC GITHUB REPOSITORY"), "eyebrow", details));
    m_repository = new QLineEdit(details);
    m_repository->setObjectName(QStringLiteral("PackPublishRepository"));
    m_repository->setAccessibleName(tr("GitHub owner and repository"));
    m_repository->setPlaceholderText(QStringLiteral("owner/pack-repository"));
    m_repository->setMaxLength(220);
    m_repository->setText(QStringLiteral("saviliy176/Prism-Faust-Fork"));
    detailLayout->addWidget(m_repository);
    auto* tokenRow = new QHBoxLayout;
    m_token = new QLineEdit(details);
    m_token->setObjectName(QStringLiteral("PackGitHubToken"));
    m_token->setAccessibleName(tr("GitHub token"));
    m_token->setEchoMode(QLineEdit::Password);
    m_token->setMaxLength(512);
    m_token->setPlaceholderText(tr("Leave empty to use a saved GitHub login"));
    tokenRow->addWidget(m_token, 1);
    m_showToken = button(tr("Show"), "PackShowTokenButton", details);
    m_showToken->setCheckable(true);
    tokenRow->addWidget(m_showToken);
    detailLayout->addLayout(tokenRow);
    connect(m_showToken, &QPushButton::toggled, this, [this](bool show) {
        m_token->setEchoMode(show ? QLineEdit::Normal : QLineEdit::Password);
        m_showToken->setText(show ? tr("Hide") : tr("Show"));
    });
    m_remember = new QCheckBox(tr("Remember connection on this device"), details);
    m_remember->setObjectName(QStringLiteral("PackRememberGitHubToken"));
    m_remember->setChecked(false);
#ifndef Q_OS_WIN
    m_remember->setEnabled(false);
    m_remember->setToolTip(tr("This build keeps GitHub tokens in memory for the current session."));
#endif
    detailLayout->addWidget(m_remember);
    m_connectionHint = label(QString(), "muted", details);
    m_connectionHint->setObjectName(QStringLiteral("PackGitHubConnectionStatus"));
    detailLayout->addWidget(m_connectionHint);
    auto* help = button(tr("Create a GitHub token…"), "PackGitHubTokenHelpButton", details);
    detailLayout->addWidget(help);
    connect(help, &QPushButton::clicked, this, [] {
        QDesktopServices::openUrl(QUrl(QStringLiteral("https://github.com/settings/personal-access-tokens/new")));
    });
    detailLayout->addWidget(label(tr("Choose this repository and grant Contents read/write access when creating the token."), "muted", details));
    detailLayout->addStretch(1);
    columns->addWidget(details, 1);

    auto* files = panel(content, m_tokens);
    auto* fileLayout = new QVBoxLayout(files);
    fileLayout->setContentsMargins(18, 16, 18, 16);
    fileLayout->setSpacing(8);
    fileLayout->addWidget(label(tr("FILES TO SHARE"), "eyebrow", files));
    m_fileSummary = label(QString(), "muted", files);
    m_fileSummary->setObjectName(QStringLiteral("PackSelectedFileSummary"));
    fileLayout->addWidget(m_fileSummary);
    m_files = new QListWidget(files);
    m_files->setObjectName(QStringLiteral("PackPublishFiles"));
    m_files->setMinimumHeight(210);
    m_files->setSelectionMode(QAbstractItemView::NoSelection);
    fileLayout->addWidget(m_files, 1);
    auto* selections = new QHBoxLayout;
    m_selectAll = button(tr("Select all"), "PackSelectAllFilesButton", files);
    m_selectNone = button(tr("Clear"), "PackClearFilesButton", files);
    selections->addWidget(m_selectAll);
    selections->addWidget(m_selectNone);
    fileLayout->addLayout(selections);
    fileLayout->addWidget(label(tr("Mods and configs are selected initially. Review the list before publishing. World saves stay local."), "muted", files));
    columns->addWidget(files, 1);
    layout->addLayout(columns);
    m_publish = button(tr("Publish pack"), "PackPublishButton", content, true);
    layout->addWidget(m_publish, 0, Qt::AlignRight);
    layout->addStretch(1);
    m_publishInputs << m_publishTitle << m_description << m_serverAddress << m_coverFile << m_chooseCover << m_clearCover
                    << m_repository << m_token << m_showToken << m_files;
    connect(m_selectAll, &QPushButton::clicked, this, [this] { setFileChecks(true); });
    connect(m_selectNone, &QPushButton::clicked, this, [this] { setFileChecks(false); });
    connect(m_files, &QListWidget::itemChanged, this, [this] { updateSelectionSummary(); });
    for (auto* field : { m_publishTitle, m_repository, m_token }) {
        connect(field, &QLineEdit::textChanged, this, [this] { updateControls(); });
    }
    connect(m_publish, &QPushButton::clicked, this, [this] {
        if (!m_publish->isEnabled()) {
            return;
        }
        const QString token = m_token->text().trimmed();
        m_showToken->setChecked(false);
        m_controller->publishPack(m_repository->text().trimmed(), token, m_remember->isChecked(),
            m_publishTitle->text().trimmed(), m_description->toPlainText().trimmed(), selectedFiles(),
            m_serverAddress->text().trimmed(), m_coverFile->text());
    });
    return page;
}

QWidget* PackSharingDialog::createManagePage()
{
    QWidget* content = nullptr;
    QVBoxLayout* layout = nullptr;
    auto* page = scrollPage(m_pages, &content, &layout);
    auto* current = panel(content, m_tokens);
    auto* currentLayout = new QVBoxLayout(current);
    currentLayout->setContentsMargins(20, 17, 20, 17);
    currentLayout->setSpacing(8);
    currentLayout->addWidget(label(tr("THIS INSTANCE"), "eyebrow", current));
    m_managedName = label(QString(), "section", current);
    m_managedName->setObjectName(QStringLiteral("PackManagedName"));
    m_managedState = label(QString(), "muted", current);
    m_managedState->setObjectName(QStringLiteral("PackManagedState"));
    currentLayout->addWidget(m_managedName);
    currentLayout->addWidget(m_managedState);
    auto* code = new QHBoxLayout;
    m_managedCode = label(QString(), "code", current);
    m_managedCode->setObjectName(QStringLiteral("PackManagedCode"));
    m_managedCode->setTextInteractionFlags(Qt::TextSelectableByMouse);
    code->addWidget(m_managedCode, 1);
    m_copyManagedCode = button(tr("Copy code"), "PackCopyManagedCodeButton", current);
    code->addWidget(m_copyManagedCode);
    currentLayout->addLayout(code);
    connect(m_copyManagedCode, &QPushButton::clicked, this, [this] {
        const QString code = m_localInfo.value(QStringLiteral("code")).toString();
        if (!code.isEmpty()) {
            QGuiApplication::clipboard()->setText(code);
            showStatus(tr("Invitation copied."));
        }
    });
    layout->addWidget(current);
    auto* updates = panel(content, m_tokens);
    auto* updateLayout = new QVBoxLayout(updates);
    updateLayout->setContentsMargins(20, 17, 20, 17);
    updateLayout->setSpacing(10);
    updateLayout->addWidget(label(tr("REVIEW CHANGES"), "eyebrow", updates));
    m_updateChanges = new QListWidget(updates);
    m_updateChanges->setObjectName(QStringLiteral("PackUpdateChanges"));
    m_updateChanges->setSelectionMode(QAbstractItemView::NoSelection);
    m_updateChanges->setMinimumHeight(120);
    m_updateChanges->setMaximumHeight(210);
    populateChanges(m_updateChanges, {}, tr("Check for updates to compare the published files."));
    updateLayout->addWidget(m_updateChanges);
    auto* updateActions = new QHBoxLayout;
    m_checkUpdates = button(tr("Check for updates"), "PackCheckUpdatesButton", updates);
    m_update = button(tr("Apply update"), "PackApplyUpdateButton", updates, true);
    updateActions->addWidget(m_checkUpdates);
    updateActions->addStretch(1);
    updateActions->addWidget(m_update);
    updateLayout->addLayout(updateActions);
    layout->addWidget(updates);
    auto* restore = panel(content, m_tokens);
    auto* restoreLayout = new QHBoxLayout(restore);
    restoreLayout->setContentsMargins(20, 16, 20, 16);
    auto* restoreText = new QVBoxLayout;
    restoreText->addWidget(label(tr("A way back"), "section", restore));
    restoreText->addWidget(label(tr("Updates snapshot managed files first. Rollback restores that snapshot; world saves stay in place."), "muted", restore));
    restoreLayout->addLayout(restoreText, 1);
    m_rollback = button(tr("Restore previous version"), "PackRollbackButton", restore);
    restoreLayout->addWidget(m_rollback);
    layout->addWidget(restore);
    layout->addStretch(1);
    connect(m_checkUpdates, &QPushButton::clicked, this, [this] {
        m_canUpdate = false;
        updateControls();
        m_controller->checkUpdates();
    });
    connect(m_update, &QPushButton::clicked, m_controller, &PackSharingController::applyUpdate);
    connect(m_rollback, &QPushButton::clicked, this, &PackSharingDialog::confirmRollback);
    return page;
}

void PackSharingDialog::refreshLocalInfo()
{
    m_localInfo = m_controller->localInfo();
    const bool hasInstance = m_localInfo.value(QStringLiteral("hasInstance")).toBool();
    const bool linked = m_localInfo.value(QStringLiteral("linked")).toBool();
    const bool published = m_localInfo.value(QStringLiteral("published")).toBool();
    const bool running = m_localInfo.value(QStringLiteral("running")).toBool();
    const QString name = m_localInfo.value(QStringLiteral("name")).toString();
    m_sourceInstance->setText(hasInstance ? name : tr("Choose an instance in your library"));
    m_sourceHint->setText(!hasInstance ? tr("Open Pack invitations with an instance selected to publish its files.")
        : running ? tr("Stop this instance before publishing or changing its managed files.")
                  : tr("The published version uses this instance's Minecraft components and selected files."));
    if (!m_detailsPrefilled && hasInstance) {
        if (m_publishTitle->text().isEmpty()) {
            m_publishTitle->setText(name);
        }
        m_description->setPlainText(m_localInfo.value(QStringLiteral("description")).toString());
        m_serverAddress->setText(m_localInfo.value(QStringLiteral("serverAddress")).toString());
        const QString repository = m_localInfo.value(QStringLiteral("repository")).toString();
        if (!repository.isEmpty()) {
            m_repository->setText(repository);
        }
        m_detailsPrefilled = true;
    }
    m_managedName->setText(hasInstance ? name : tr("No instance selected"));
    m_managedState->setText(linked ? tr("Linked pack · installed revision %1%2")
        .arg(m_localInfo.value(QStringLiteral("revision")).toLongLong())
        .arg(running ? tr(" · currently running") : QString())
        : published ? tr("Published pack · author revision %1").arg(m_localInfo.value(QStringLiteral("revision")).toLongLong())
                    : tr("Install a shared pack or publish this instance to link it to an invitation."));
    m_managedCode->setText(m_localInfo.value(QStringLiteral("code")).toString());
    const bool saved = m_controller->savedCredentialAvailable();
    m_connectionHint->setText(saved ? tr("A saved GitHub connection is available on this device.")
                                  : tr("Leave the token empty to use a saved GitHub login, or enter a repository-scoped token."));
    m_token->setPlaceholderText(tr("Leave empty to use a saved GitHub login"));
    m_publish->setText(published ? tr("Publish new revision") : tr("Publish pack"));
    if (m_files->count() == 0 && hasInstance) {
        auto candidates = m_controller->candidateFiles();
        candidates.sort(Qt::CaseInsensitive);
        const QSignalBlocker blocker(m_files);
        for (const auto& path : candidates) {
            auto* item = new QListWidgetItem(path, m_files);
            item->setData(Qt::UserRole, path);
            item->setToolTip(safeTooltip(path));
            item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
            const QString canonical = QString(path).replace('\\', '/');
            item->setCheckState(canonical.startsWith(QStringLiteral("minecraft/mods/")) ||
                canonical.startsWith(QStringLiteral("minecraft/config/")) || canonical.startsWith(QStringLiteral("mods/")) ||
                canonical.startsWith(QStringLiteral("config/")) ? Qt::Checked : Qt::Unchecked);
        }
    }
    updateSelectionSummary();
    updateControls();
}

QStringList PackSharingDialog::selectedFiles() const
{
    QStringList result;
    for (int i = 0; i < m_files->count(); ++i) {
        const auto* item = m_files->item(i);
        if (item->checkState() == Qt::Checked) {
            result.append(item->data(Qt::UserRole).toString());
        }
    }
    return result;
}

void PackSharingDialog::setFileChecks(bool checked)
{
    const QSignalBlocker blocker(m_files);
    for (int i = 0; i < m_files->count(); ++i) {
        m_files->item(i)->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
    }
    updateSelectionSummary();
}

void PackSharingDialog::updateSelectionSummary()
{
    if (!m_files || !m_fileSummary) {
        return;
    }
    const int count = selectedFiles().size();
    m_fileSummary->setText(tr("%1 of %2 files selected").arg(count).arg(m_files->count()));
    updateControls();
}

void PackSharingDialog::updateControls()
{
    if (!m_install || !m_publish || !m_rollback) {
        return;
    }
    const bool hasInstance = m_localInfo.value(QStringLiteral("hasInstance")).toBool();
    const bool linked = m_localInfo.value(QStringLiteral("linked")).toBool();
    const bool running = m_localInfo.value(QStringLiteral("running")).toBool();
    for (auto* input : m_inputs) {
        input->setEnabled(!m_busy);
    }
    for (auto* input : m_publishInputs) {
        input->setEnabled(!m_busy && hasInstance && !running);
    }
#ifdef Q_OS_WIN
    m_remember->setEnabled(!m_busy && hasInstance && !running);
#endif
    m_inspect->setEnabled(!m_busy && !m_code->text().trimmed().isEmpty());
    m_install->setEnabled(!m_busy && m_canInstall && !m_instanceName->text().trimmed().isEmpty());
    const QRegularExpression repository(QStringLiteral("^[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+$"));
    m_publish->setEnabled(!m_busy && hasInstance && !running &&
        !m_publishTitle->text().trimmed().isEmpty() && repository.match(m_repository->text().trimmed()).hasMatch());
    m_selectAll->setEnabled(!m_busy && hasInstance && !running && m_files->count() > 0);
    m_selectNone->setEnabled(!m_busy && hasInstance && !running && m_files->count() > 0);
    m_checkUpdates->setEnabled(!m_busy && linked);
    m_update->setEnabled(!m_busy && !running && linked && m_canUpdate);
    m_rollback->setEnabled(!m_busy && !running && m_localInfo.value(QStringLiteral("rollbackAvailable")).toBool());
    m_copyManagedCode->setEnabled(!m_managedCode->text().isEmpty());
    m_copyResult->setEnabled(!m_resultCode->text().isEmpty());
    m_resultRow->setVisible(!m_resultCode->text().isEmpty());
}

void PackSharingDialog::showPreview(const QVariantMap& preview)
{
    m_canInstall = preview.value(QStringLiteral("canInstall")).toBool();
    m_canUpdate = preview.value(QStringLiteral("canUpdate")).toBool();
    if (!preview.contains(QStringLiteral("title"))) {
        m_previewTitle->setText(tr("Ready for a pack preview"));
        m_previewDescription->setText(tr("Published pack information appears after its invitation is checked."));
        m_previewDescription->setToolTip(QString());
        m_previewMeta->setText(tr("Waiting for a published version"));
        m_previewCover->clear();
        m_previewCover->hide();
        m_previewComponents->clear();
        m_previewComponents->hide();
        populateChanges(m_installChanges, {}, tr("Check the invitation to view its managed files."));
        populateChanges(m_updateChanges, {}, tr("Check for updates to compare the published files."));
        updateControls();
        return;
    }
    const QString title = preview.value(QStringLiteral("title")).toString();
    const QString description = preview.value(QStringLiteral("description")).toString();
    m_previewTitle->setText(title);
    m_previewCover->clear();
    m_previewCover->hide();
    const QByteArray cover = preview.value(QStringLiteral("coverBytes")).toByteArray();
    if (!cover.isEmpty() && cover.size() <= 2 * 1024 * 1024) {
        QBuffer buffer;
        buffer.setData(cover);
        if (buffer.open(QIODevice::ReadOnly)) {
            QImageReader reader(&buffer);
            const QSize size = reader.size();
            if (size.isValid() && size.width() <= 2048 && size.height() <= 2048) {
                const qreal dpr = std::max(1.0, devicePixelRatioF());
                reader.setScaledSize(size.scaled(qRound(72 * dpr), qRound(72 * dpr), Qt::KeepAspectRatio));
                const QImage image = reader.read();
                if (!image.isNull()) {
                    QPixmap pixmap = QPixmap::fromImage(image);
                    pixmap.setDevicePixelRatio(dpr);
                    m_previewCover->setPixmap(pixmap);
                    m_previewCover->show();
                }
            }
        }
    }
    m_previewDescription->setText(description.isEmpty() ? tr("No description was provided for this version.") : description);
    m_previewDescription->setToolTip(safeTooltip(description));
    m_previewMeta->setText(tr("Minecraft %1  ·  revision %2  ·  %3 files  ·  %4")
        .arg(preview.value(QStringLiteral("minecraftVersion")).toString())
        .arg(preview.value(QStringLiteral("revision")).toLongLong())
        .arg(preview.value(QStringLiteral("fileCount")).toLongLong())
        .arg(byteLabel(preview.value(QStringLiteral("totalBytes")).toLongLong())));
    QString components = preview.value(QStringLiteral("componentSummary")).toString();
    if (components.isEmpty()) {
        components = preview.value(QStringLiteral("components")).toStringList().join(QStringLiteral(" · "));
    }
    const QString server = preview.value(QStringLiteral("serverAddress")).toString();
    if (!server.isEmpty()) {
        if (!components.isEmpty()) {
            components += QStringLiteral("\n");
        }
        components += tr("Server: %1").arg(server);
    }
    m_previewComponents->setText(components);
    m_previewComponents->setVisible(!components.isEmpty());
    const auto changes = preview.value(QStringLiteral("changes")).toStringList();
    populateChanges(m_installChanges, changes, tr("No managed-file changes in this preview."));
    populateChanges(m_updateChanges, changes, tr("The managed files match this published version."));
    if (m_instanceName->text().trimmed().isEmpty()) {
        m_instanceName->setText(title);
    }
    if (m_canUpdate) {
        m_managedState->setText(tr("Update preview ready · published revision %1")
            .arg(preview.value(QStringLiteral("revision")).toLongLong()));
    }
    updateControls();
}

void PackSharingDialog::setBusy(bool busy)
{
    m_busy = busy;
    m_progress->setVisible(busy);
    m_cancel->setVisible(busy);
    if (busy) {
        m_progress->setRange(0, 0);
    } else {
        m_progress->setRange(0, 100);
        m_progress->setValue(0);
        refreshLocalInfo();
        if (m_closeWhenIdle) {
            QTimer::singleShot(0, this, [this] {
                if (m_closeWhenIdle && !m_busy) {
                    m_token->clear();
                    QDialog::reject();
                }
            });
        }
    }
    updateControls();
}

void PackSharingDialog::showStatus(const QString& message, bool error)
{
    m_status->setText(message);
    m_status->setToolTip(safeTooltip(message));
    m_status->setStyleSheet(QStringLiteral("color: %1;").arg(error ? m_tokens.danger.name() : m_tokens.textSecondary.name()));
}

void PackSharingDialog::setInvitationCode(const QString& code)
{
    m_code->setText(code.trimmed());
    m_navigation->button(0)->setChecked(true);
    m_pages->setCurrentIndex(0, false);
    m_code->setFocus();
}

void PackSharingDialog::confirmRollback()
{
    if (m_busy || !m_rollback->isEnabled()) {
        return;
    }
    QMessageBox confirm(this);
    confirm.setWindowTitle(tr("Restore previous pack version?"));
    confirm.setIcon(QMessageBox::Question);
    confirm.setTextFormat(Qt::PlainText);
    confirm.setText(tr("Restore the previous managed-file snapshot for %1?")
        .arg(m_localInfo.value(QStringLiteral("name")).toString()));
    confirm.setInformativeText(tr("Files added by the update will be removed and previous managed files restored. World saves and other local files stay in place."));
    confirm.setStandardButtons(QMessageBox::Yes | QMessageBox::Cancel);
    confirm.setDefaultButton(QMessageBox::Cancel);
    if (auto* restore = confirm.button(QMessageBox::Yes)) {
        restore->setText(tr("Restore previous version"));
    }
    if (confirm.exec() == QMessageBox::Yes) {
        m_controller->rollback();
    }
}

void PackSharingDialog::applyDesignTokens(const DesignTokens& tokens)
{
    if (m_styling) {
        return;
    }
    m_styling = true;
    m_tokens = tokens;
    m_tokens.bgDeep = valid(tokens.bgDeep, tokens.isDark ? "#091815" : "#F0F5F3");
    m_tokens.surfaceSolid = valid(tokens.surfaceSolid, tokens.isDark ? "#102A23" : "#FFFFFF");
    m_tokens.raisedBg = valid(tokens.raisedBg, tokens.isDark ? "#0B211B" : "#F4F8F6");
    m_tokens.textPrimary = valid(tokens.textPrimary, tokens.isDark ? "#EAFBF3" : "#152C23");
    m_tokens.textSecondary = valid(tokens.textSecondary, tokens.isDark ? "#AACBBE" : "#49675A");
    m_tokens.textMuted = valid(tokens.textMuted, tokens.isDark ? "#819F91" : "#637F70");
    m_tokens.accent = valid(tokens.accent, "#10B981");
    m_tokens.accent2 = valid(tokens.accent2, "#06B6D4");
    m_tokens.accentText = valid(tokens.accentText, "#04251C");
    m_tokens.danger = valid(tokens.danger, tokens.isDark ? "#FF8D9D" : "#A92740");
    m_tokens.surfaceGlass = valid(tokens.surfaceGlass, tokens.isDark ? "#112D25" : "#FFFFFF");
    m_tokens.borderSubtle = valid(tokens.borderSubtle, tokens.isDark ? "#294D3E" : "#CFDFD6");
    m_tokens.borderGlow = valid(tokens.borderGlow, "#38D5A4");
    m_tokens.surfaceHover = valid(tokens.surfaceHover, tokens.isDark ? "#1C4033" : "#E4F1E9");
    QFont uiFont = font();
    if (!m_tokens.fontFamily.isEmpty()) {
        uiFont.setFamily(m_tokens.fontFamily);
    }
    uiFont.setPixelSize(12);
    setFont(uiFont);
    QFont codeFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    if (!m_tokens.monoFontFamily.isEmpty()) {
        codeFont.setFamily(m_tokens.monoFontFamily);
    }
    codeFont.setPixelSize(12);
    for (auto* code : { m_code, m_resultCode, m_repository }) {
        if (code) {
            code->setFont(codeFont);
        }
    }
    m_managedCode->setFont(codeFont);
    const QString sheet = QStringLiteral(R"(
QDialog#PackSharingDialog { background: %1; color: %2; }
QWidget#PackPageContent { background: transparent; }
QLabel { color: %2; background: transparent; }
QLabel[role="heading"] { font-size: 26px; font-weight: 700; }
QLabel[role="section"] { font-size: 18px; font-weight: 600; }
QLabel[role="eyebrow"] { color: %3; font-size: 10px; font-weight: 700; }
QLabel[role="muted"] { color: %4; font-size: 11px; }
QLabel[role="badge"] { color: %3; background: %5; border: 1px solid %6; border-radius: 8px; padding: 6px 9px; font-size: 10px; }
QLabel[role="code"] { color: %3; font-size: 14px; font-weight: 600; }
QLineEdit, QPlainTextEdit, QListWidget { color: %2; background: %5; border: 1px solid %6; border-radius: 8px; padding: 8px; selection-background-color: %7; }
QLineEdit { min-height: 22px; }
QLineEdit:focus, QPlainTextEdit:focus, QListWidget:focus { border-color: %3; }
QLineEdit:disabled, QPlainTextEdit:disabled, QListWidget:disabled { color: %4; }
QPushButton { color: %2; background: %8; border: 1px solid %6; border-radius: 9px; padding: 7px 13px; font-weight: 600; }
QPushButton:hover { background: %9; border-color: %3; }
QPushButton:pressed { background: %5; }
QPushButton[primary="true"] { color: %10; background: qlineargradient(x1:0,y1:0,x2:1,y2:1,stop:0 %3,stop:1 %11); border-color: %3; }
QPushButton[primary="true"]:hover { border-color: %2; }
QPushButton[navigation="true"] { color: %4; background: transparent; min-height: 26px; }
QPushButton[navigation="true"]:checked { color: %3; background: %8; border-color: %3; }
QPushButton:disabled { color: %4; background: %5; border-color: %6; }
QCheckBox { color: %4; spacing: 7px; padding: 4px 0; }
QCheckBox::indicator { width: 15px; height: 15px; border: 1px solid %6; border-radius: 4px; background: %5; }
QCheckBox::indicator:checked { background: %3; border-color: %3; }
QListWidget::item { padding: 6px 3px; }
QListWidget::indicator { width: 14px; height: 14px; }
QProgressBar { border: none; border-radius: 2px; background: %5; }
QProgressBar::chunk { background: %3; border-radius: 2px; }
QScrollBar:vertical { width: 8px; background: transparent; margin: 0; }
QScrollBar::handle:vertical { min-height: 28px; border-radius: 4px; background: %6; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
)")
        .arg(m_tokens.bgDeep.name(), m_tokens.textPrimary.name(), m_tokens.accent.name(), m_tokens.textSecondary.name(),
             m_tokens.raisedBg.name(), m_tokens.borderSubtle.name(), m_tokens.accent.name(), m_tokens.surfaceSolid.name(),
             m_tokens.surfaceHover.name(), m_tokens.accentText.name(), m_tokens.accent2.name());
    setStyleSheet(sheet);
    for (auto* card : findChildren<HoverGlowCard*>()) {
        card->applyDesignTokens(m_tokens);
    }
    if (auto* mark = findChild<QWidget*>(QStringLiteral("PackSharingMark"))) {
        static_cast<PackMark*>(mark)->setTokens(m_tokens);
    }
    DwmTitleBar::apply(this, m_tokens.bgDeep, m_tokens.textPrimary, m_tokens.isDark);
    m_styling = false;
    update();
}

void PackSharingDialog::changeEvent(QEvent* event)
{
    QDialog::changeEvent(event);
    if (event->type() == QEvent::ApplicationPaletteChange || event->type() == QEvent::ThemeChange) {
        applyDesignTokens(DesignTokens::current());
    }
}

void PackSharingDialog::reject()
{
    if (m_busy) {
        if (!m_closeWhenIdle) {
            m_closeWhenIdle = true;
            m_controller->cancel();
        }
        return;
    }
    m_token->clear();
    QDialog::reject();
}

void PackSharingDialog::closeEvent(QCloseEvent* event)
{
    if (m_busy) {
        reject();
        event->ignore();
        return;
    }
    m_token->clear();
    QDialog::closeEvent(event);
}
