// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Fork by Faust - Minecraft Launcher
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, version 3.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#include "ThemeStyleSheet.h"

#include <algorithm>

namespace {

QString hex(const QColor& c)
{
    return c.name(QColor::HexRgb);
}

QString rgba(const QColor& c, int alphaOverride = -1)
{
    const int a = alphaOverride >= 0 ? std::clamp(alphaOverride, 0, 255) : c.alpha();
    return QStringLiteral("rgba(%1, %2, %3, %4)").arg(c.red()).arg(c.green()).arg(c.blue()).arg(QString::number(a / 255.0, 'f', 3));
}

QString quoteFontFamily(QString family)
{
    family.replace(QLatin1Char('"'), QString());
    return QStringLiteral("\"%1\"").arg(family);
}

QColor blendColor(const QColor& base, const QColor& overlay, double alpha)
{
    const double t = std::clamp(alpha, 0.0, 1.0);
    const double inv = 1.0 - t;
    return QColor::fromRgbF(static_cast<float>(base.redF() * inv + overlay.redF() * t),
                            static_cast<float>(base.greenF() * inv + overlay.greenF() * t),
                            static_cast<float>(base.blueF() * inv + overlay.blueF() * t), 1.0f);
}

QString blendHex(const QColor& base, const QColor& overlay, double alpha)
{
    return blendColor(base, overlay, alpha).name(QColor::HexRgb);
}

}  // namespace

namespace ThemeStyleSheet {

QString build(const DesignTokens& t)
{
    const int rCtrl = qMin(t.controlRadius(), 14);
    const int rCard = qMin(t.cardRadius(), 18);
    const int rKey = qMin(rCtrl, 6);
    const int rBar = t.baseRadius == 0 ? 0 : 4;

    const int padSm = t.padSm();
    const int padMd = t.padMd();
    const int padLg = t.padLg();
    const int tbPad = t.compactToolbar ? 4 : (t.density == UiDensity::Compact ? 4 : 8);
    const int btnPadV = t.density == UiDensity::Compact ? 4 : (t.density == UiDensity::Spacious ? 8 : 6);
    const int btnPadH = t.density == UiDensity::Compact ? 10 : (t.density == UiDensity::Spacious ? 16 : 12);
    const int inputPadV = t.density == UiDensity::Compact ? 4 : (t.density == UiDensity::Spacious ? 8 : 6);
    const int inputPadH = 10;

    const QColor solidBg = t.bgDeep.isValid() ? t.bgDeep : t.canvasBg;
    const QColor solidSurface = t.surfaceSolid.isValid() ? t.surfaceSolid : t.cardBg;
    const QColor solidSidebar = t.sidebarBg.isValid() ? t.sidebarBg : blendColor(solidBg, solidSurface, 0.65);
    const QColor accent2 = t.accent2.isValid() ? t.accent2 : t.accent;
    const QColor borderSubtle = t.borderSubtle.isValid() ? t.borderSubtle : t.hairline;
    const QColor borderGlow = t.borderGlow.isValid() ? t.borderGlow : t.accent;

    const QString bgDeep = hex(solidBg);
    const QString sidebarBg = hex(solidSidebar);
    const QString cardBg = hex(solidSurface);
    const QString raisedBg = hex(t.raisedBg);
    const QString hoverBg = hex(t.hoverBg);
    const QString selectedBg = hex(t.selectedBg);
    const QString hairline = rgba(borderSubtle);
    const QString hairlineSolid = hex(t.hairline);
    const QString borderGlowCss = rgba(borderGlow);
    const QString textPrimary = hex(t.textPrimary);
    const QString textSecondary = hex(t.textSecondary);
    const QString textMuted = hex(t.textMuted);
    const QString accent = hex(t.accent);
    const QString accent2Hex = hex(accent2);
    const QString accentHover = blendHex(t.accent, t.isDark ? QColor(255, 255, 255) : QColor(0, 0, 0), 0.12);
    const QString accent2Hover = blendHex(accent2, t.isDark ? QColor(255, 255, 255) : QColor(0, 0, 0), 0.12);
    const QString accentPressed = blendHex(t.accent, QColor(0, 0, 0), 0.16);
    const QString accent2Pressed = blendHex(accent2, QColor(0, 0, 0), 0.16);
    const QString accentText = hex(t.accentText);
    const QString accentSoft = hex(t.accentSoft);
    const QString danger = hex(t.danger);
    const QString dangerText = hex(DesignTokens::bestForegroundFor(t.danger, QColor(QStringLiteral("#14080A")), QColor(QStringLiteral("#FFFFFF"))));
    const QString dangerSoft = blendHex(solidSurface, t.danger, t.isDark ? 0.22 : 0.12);
    const QString positive = hex(t.positive);
    const QString warning = hex(t.warning);
    const QString disabledText = blendHex(solidBg, t.textMuted, 0.72);
    const QString disabledBg = blendHex(solidBg, t.raisedBg, 0.55);
    const QString scrollHandle = rgba(t.isDark ? t.textSecondary : t.textMuted, t.isDark ? 82 : 92);
    const QString scrollHandleHover = rgba(t.accent, 196);

    const QString sidebarAccentBorder = t.accentBar ? QStringLiteral("2px solid %1").arg(accent) : QStringLiteral("2px solid transparent");
    const QString monoFamily = t.monoFontFamily.isEmpty() ? QStringLiteral("monospace") : quoteFontFamily(t.monoFontFamily);

    QString qss;
    qss.reserve(14336);

    // Base surfaces & chrome (keep FaustShell and custom painted pages transparent!)
    qss += QStringLiteral(R"(
QMainWindow, QDialog, QMessageBox, QWizard {
    background-color: %1;
    color: %2;
}

QWidget#faustWorkspaceContainer {
    background-color: %1;
}

QWidget#faustInstanceHeader {
    background-color: %3;
    border-bottom: 1px solid %4;
}

QLabel {
    color: %2;
    background-color: transparent;
    font-style: normal;
}

QLabel[faustText="secondary"] {
    color: %5;
}

QLabel[faustText="muted"] {
    color: %6;
}

QLabel#faustPageHeader {
    color: %2;
    background-color: %1;
    border-bottom: 1px solid %4;
    padding: %7px %8px;
    font-weight: 600;
}

QLabel[faustKeycap="true"] {
    background-color: %9;
    color: %6;
    border: 1px solid %4;
    border-radius: %10px;
    padding: 0px 4px;
    font-family: %11;
    font-size: 10px;
    font-weight: 500;
}
)")
               .arg(bgDeep, textPrimary, cardBg, hairline, textSecondary, textMuted)
               .arg(padSm)
               .arg(padLg)
               .arg(raisedBg)
               .arg(rKey)
               .arg(monoFamily);

    // Toolbars (legacy escape hatch), menus, status bar, tooltips
    qss += QStringLiteral(R"(
QToolBar {
    background-color: %1;
    border: none;
    spacing: 4px;
    padding: %2px;
}

QToolBar#mainToolBar {
    border-bottom: 1px solid %3;
}

QToolBar#instanceToolBar {
    border-left: 1px solid %3;
}

QToolBar#newsToolBar {
    border-top: 1px solid %3;
}

QToolBar::separator {
    background-color: %3;
    width: 1px;
    height: 1px;
    margin: 4px;
}

QMenuBar {
    background-color: %1;
    color: %4;
    border-bottom: 1px solid %3;
    padding: 0px 4px;
}

QMenuBar::item {
    background-color: transparent;
    padding: 4px 8px;
    border-radius: %5px;
    color: %4;
}

QMenuBar::item:selected, QMenuBar::item:pressed {
    background-color: %6;
    color: %7;
}

QMenu {
    background-color: %8;
    color: %7;
    border: 1px solid %9;
    border-radius: %5px;
    padding: 6px;
}

QMenu::item {
    padding: 6px 20px 6px 10px;
    border-radius: %10px;
    color: %7;
}

QMenu::item:selected {
    background-color: %11;
    color: %7;
}

QMenu::item:disabled {
    color: %12;
}

QMenu::separator {
    height: 1px;
    background-color: %3;
    margin: 4px 8px;
}

QStatusBar {
    background-color: %1;
    color: %4;
    border-top: 1px solid %3;
    padding: 0px 8px;
}

QStatusBar::item {
    border: none;
}

QToolTip {
    background-color: %8;
    color: %7;
    border: 1px solid %9;
    border-radius: %10px;
    padding: 6px 10px;
}
)")
               .arg(sidebarBg)
               .arg(tbPad)
               .arg(hairline, textSecondary)
               .arg(rCtrl)
               .arg(hoverBg, textPrimary, cardBg, borderGlowCss)
               .arg(qMin(rCtrl, 8))
               .arg(selectedBg, disabledText);

    // Buttons & ToolButtons — vibrant gradient primary CTAs, crisp glass secondary buttons
    qss += QStringLiteral(R"(
QPushButton {
    background-color: %1;
    color: %2;
    border: 1px solid %3;
    border-radius: %4px;
    padding: %5px %6px;
    font-weight: 500;
    font-style: normal;
}

QPushButton:hover {
    background-color: %7;
    border-color: %8;
}

QPushButton:pressed {
    background-color: %9;
    border-color: %10;
}

QPushButton:focus {
    border-color: %10;
}

QPushButton:disabled {
    background-color: %11;
    color: %12;
    border-color: %3;
}

QPushButton:default, QPushButton[faustRole="primary"] {
    background-color: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 %10, stop:1 %13);
    color: %14;
    border: 1px solid %10;
    font-weight: 600;
}

QPushButton:default:hover, QPushButton[faustRole="primary"]:hover {
    background-color: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 %15, stop:1 %16);
    border-color: %15;
}

QPushButton:default:pressed, QPushButton[faustRole="primary"]:pressed {
    background-color: qlineargradient(x1:0, y1:0, x2:1, y2:1, stop:0 %17, stop:1 %18);
    border-color: %17;
}

QPushButton[faustRole="danger"] {
    background-color: %19;
    color: %20;
    border: 1px solid %20;
}

QPushButton[faustRole="danger"]:hover {
    background-color: %20;
    color: %21;
}

QPushButton[faustRole="ghost"], QPushButton[flat="true"] {
    background-color: transparent;
    border: 1px solid transparent;
    padding: 4px;
}

QPushButton[faustRole="ghost"]:hover, QPushButton[flat="true"]:hover {
    background-color: %7;
    border-color: %3;
}

QToolButton {
    background-color: transparent;
    color: %2;
    border: 1px solid transparent;
    border-radius: %4px;
    padding: 4px 8px;
    font-weight: 500;
}

QToolButton:hover {
    background-color: %7;
    border-color: %3;
}

QToolButton:pressed, QToolButton:checked {
    background-color: %9;
    border-color: %8;
    color: %2;
}

QToolButton:disabled {
    color: %12;
}

QToolButton::menu-indicator {
    image: none;
}

QToolButton[popupMode="1"] {
    padding-right: 16px;
}

QToolButton[popupMode="1"]::menu-button {
    border: none;
    width: 16px;
}
)")
               .arg(raisedBg, textPrimary, hairline)
               .arg(rCtrl)
               .arg(btnPadV)
               .arg(btnPadH)
               .arg(hoverBg, borderGlowCss, selectedBg, accent, disabledBg, disabledText, accent2Hex, accentText, accentHover,
                    accent2Hover, accentPressed, accent2Pressed, dangerSoft, danger, dangerText);

    // Inputs, text editors, combo boxes, spin boxes
    qss += QStringLiteral(R"(
QLineEdit, QPlainTextEdit, QTextEdit, QSpinBox, QDoubleSpinBox, QComboBox, QFontComboBox {
    background-color: %1;
    color: %2;
    border: 1px solid %3;
    border-radius: %4px;
    padding: %5px %6px;
    selection-background-color: %7;
    selection-color: %8;
    font-style: normal;
}

QLineEdit:hover, QPlainTextEdit:hover, QTextEdit:hover,
QSpinBox:hover, QDoubleSpinBox:hover, QComboBox:hover, QFontComboBox:hover {
    border-color: %9;
}

QLineEdit:focus, QPlainTextEdit:focus, QTextEdit:focus,
QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus, QFontComboBox:focus {
    border-color: %7;
}

QLineEdit:disabled, QPlainTextEdit:disabled, QTextEdit:disabled,
QSpinBox:disabled, QDoubleSpinBox:disabled, QComboBox:disabled, QFontComboBox:disabled {
    background-color: %10;
    color: %11;
}

QLineEdit#faustSearchBar {
    background-color: %12;
    border: 1px solid %3;
    border-radius: %4px;
    padding: 4px 10px;
}

QLineEdit#faustSearchBar:focus {
    border-color: %7;
}

QComboBox::drop-down, QFontComboBox::drop-down {
    subcontrol-origin: padding;
    subcontrol-position: top right;
    width: 20px;
    border-left: 1px solid transparent;
}

QComboBox QAbstractItemView, QFontComboBox QAbstractItemView {
    background-color: %12;
    color: %2;
    border: 1px solid %9;
    border-radius: %4px;
    padding: 4px;
    selection-background-color: %13;
    selection-color: %2;
    outline: 0;
}

QSpinBox, QDoubleSpinBox {
    padding-right: 20px;
}
)")
               .arg(raisedBg, textPrimary, hairline)
               .arg(rCtrl)
               .arg(inputPadV)
               .arg(inputPadH)
               .arg(accent, accentText, borderGlowCss, disabledBg, disabledText, cardBg, selectedBg);

    // Checkboxes, radio buttons, vibrant sliders, gradient progress bars
    qss += QStringLiteral(R"(
QCheckBox, QRadioButton {
    color: %1;
    spacing: 8px;
    font-style: normal;
}

QCheckBox:disabled, QRadioButton:disabled {
    color: %2;
}

QSlider::groove:horizontal {
    height: 5px;
    background-color: %3;
    border-radius: %4px;
}

QSlider::sub-page:horizontal {
    height: 5px;
    background-color: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 %5, stop:1 %6);
    border-radius: %4px;
}

QSlider::handle:horizontal {
    background-color: %7;
    border: 2px solid %5;
    width: 12px;
    height: 12px;
    margin: -5px 0px;
    border-radius: %8px;
}

QSlider::handle:horizontal:hover {
    background-color: %5;
    border-color: %6;
}

QProgressBar {
    background-color: %3;
    border: none;
    border-radius: %4px;
    min-height: 5px;
    max-height: 16px;
    text-align: center;
    color: %9;
    font-size: 11px;
}

QProgressBar::chunk {
    background-color: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 %5, stop:1 %6);
    border-radius: %4px;
}
)")
               .arg(textPrimary, disabledText, hairline)
               .arg(rBar)
               .arg(accent, accent2Hex, cardBg)
               .arg(t.baseRadius == 0 ? 0 : 8)
               .arg(textSecondary);

    // Group boxes, frames, splitters, scroll areas
    qss += QStringLiteral(R"(
QGroupBox {
    background-color: %1;
    border: 1px solid %2;
    border-radius: %3px;
    margin-top: 12px;
    padding: %4px;
    padding-top: %5px;
    font-weight: 500;
    color: %6;
}

QGroupBox::title {
    subcontrol-origin: margin;
    subcontrol-position: top left;
    left: 12px;
    padding: 0px 6px;
    color: %7;
    background-color: transparent;
}

QGroupBox[faustFlat="true"] {
    background-color: transparent;
    border: none;
    margin-top: 0px;
    padding: 0px;
}

QFrame[frameShape="4"], QFrame[frameShape="5"] {
    color: %2;
    background-color: %2;
    border: none;
}

QSplitter::handle {
    background-color: %2;
}

QSplitter::handle:horizontal {
    width: 1px;
}

QSplitter::handle:vertical {
    height: 1px;
}

QScrollArea {
    background-color: transparent;
    border: none;
}
)")
               .arg(cardBg, hairline)
               .arg(rCard)
               .arg(padMd)
               .arg(padLg)
               .arg(textPrimary, textSecondary);

    // Tabs
    qss += QStringLiteral(R"(
QTabWidget::pane {
    background-color: %1;
    border: 1px solid %2;
    border-radius: %3px;
    top: -1px;
}

QTabBar::tab {
    background-color: transparent;
    color: %4;
    border: none;
    border-bottom: 2px solid transparent;
    padding: 8px 12px;
    margin-right: 4px;
    font-weight: 500;
}

QTabBar::tab:hover {
    color: %5;
    background-color: %6;
    border-top-left-radius: %7px;
    border-top-right-radius: %7px;
}

QTabBar::tab:selected {
    color: %5;
    border-bottom: 2px solid %8;
}
)")
               .arg(cardBg, hairline)
               .arg(rCard)
               .arg(textSecondary, textPrimary, hoverBg)
               .arg(rCtrl)
               .arg(accent);

    // Item views, headers, PageContainer sidebar rail
    qss += QStringLiteral(R"(
QTreeView, QListView, QTableView {
    background-color: %1;
    alternate-background-color: %2;
    color: %3;
    border: 1px solid %4;
    border-radius: %5px;
    outline: 0;
}

QTreeView::item, QListView::item, QTableView::item {
    padding: 4px 8px;
    border-radius: %6px;
}

QTreeView::item:hover, QListView::item:hover, QTableView::item:hover {
    background-color: %7;
}

QTreeView::item:selected, QListView::item:selected, QTableView::item:selected {
    background-color: %8;
    color: %3;
}

QHeaderView::section {
    background-color: %9;
    color: %10;
    border: none;
    border-bottom: 1px solid %4;
    border-right: 1px solid %4;
    padding: 4px 8px;
    font-weight: 500;
}

QHeaderView::section:last {
    border-right: none;
}

QAbstractItemView[_kde_side_panel_view="true"],
QListView[_kde_side_panel_view="true"] {
    background-color: %11;
    border: none;
    border-right: 1px solid %4;
    border-radius: 0px;
    padding: 8px 4px;
    outline: 0;
}

QListView[_kde_side_panel_view="true"]::item {
    color: %10;
    padding: 8px 12px;
    margin: 2px 4px;
    border-left: 2px solid transparent;
    border-radius: %6px;
}

QListView[_kde_side_panel_view="true"]::item:hover {
    background-color: %7;
    color: %3;
}

QListView[_kde_side_panel_view="true"]::item:selected {
    background-color: %8;
    color: %3;
    border-left: %12;
}

InstanceView {
    background-color: %13;
    border: none;
    border-radius: 0px;
}
)")
               .arg(cardBg, raisedBg, textPrimary, hairline)
               .arg(rCard)
               .arg(rCtrl)
               .arg(hoverBg, selectedBg, raisedBg, textSecondary, sidebarBg, sidebarAccentBorder, bgDeep);

    // Sleek minimal translucent scrollbars (no clunky arrows)
    qss += QStringLiteral(R"(
QScrollBar:vertical {
    background-color: transparent;
    width: 8px;
    margin: 2px 0px;
    border: none;
}

QScrollBar::handle:vertical {
    background-color: %1;
    min-height: 28px;
    border-radius: %2px;
    margin: 0px 2px;
}

QScrollBar::handle:vertical:hover {
    background-color: %3;
}

QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical,
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {
    background: none;
    height: 0px;
    border: none;
}

QScrollBar:horizontal {
    background-color: transparent;
    height: 8px;
    margin: 0px 2px;
    border: none;
}

QScrollBar::handle:horizontal {
    background-color: %1;
    min-width: 28px;
    border-radius: %2px;
    margin: 2px 0px;
}

QScrollBar::handle:horizontal:hover {
    background-color: %3;
}

QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal,
QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal {
    background: none;
    width: 0px;
    border: none;
}
)")
               .arg(scrollHandle)
               .arg(t.baseRadius == 0 ? 0 : 2)
               .arg(scrollHandleHover);

    // Helper role properties
    qss += QStringLiteral(R"(
QFrame[faustCard="true"] {
    background-color: %1;
    border: 1px solid %2;
    border-radius: %3px;
}

QFrame[faustAccentTint="true"] {
    background-color: %4;
    border: 1px solid %5;
    border-radius: %3px;
}

QLabel[faustStatus="positive"] { color: %6; }
QLabel[faustStatus="warning"]  { color: %7; }
QLabel[faustStatus="danger"]   { color: %8; }
)")
               .arg(cardBg, hairlineSolid)
               .arg(rCard)
               .arg(accentSoft, accent, positive, warning, danger);

    return qss;
}

}  // namespace ThemeStyleSheet
