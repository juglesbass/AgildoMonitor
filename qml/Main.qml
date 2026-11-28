import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import QtCore
import org.kde.kirigami as Kirigami

ApplicationWindow {
    id: win

    title: "Agildo Monitor"
    visible: true
    color: "transparent"

    Settings {
        id: winSettings
        category: "Window"
        property int normalWidth: 1020
        property int normalHeight: 680
    }

    property bool optionsMenuOpen: false
    property bool aboutDialogOpen: false
    property var pendingKillProc: null
    property string toastMessage: ""
    property bool toastIsError: false

    width: monitor.compactMode ? 650 : Math.max(820, winSettings.normalWidth)
    height: monitor.compactMode ? 192 : Math.max(580, winSettings.normalHeight)
    minimumWidth: monitor.compactMode ? 540 : 780
    minimumHeight: monitor.compactMode ? 184 : 540

    function syncBlur() {
        monitor.applyWindowBlur(win, true, 0)
    }

    function showToast(msg, isErr) {
        toastMessage = msg
        toastIsError = isErr
        toastTimer.restart()
    }

    function tempColor(c, fallbackColor) {
        if (c >= 85) return "#FF5C5C"
        if (c >= 72) return "#F59E0B"
        return fallbackColor
    }

    Timer {
        id: toastTimer
        interval: 3200
        repeat: false
        onTriggered: win.toastMessage = ""
    }

    Component.onCompleted: Qt.callLater(syncBlur)
    onWidthChanged: {
        if (!monitor.compactMode && width >= 780) {
            winSettings.normalWidth = width
        }
        Qt.callLater(syncBlur)
    }
    onHeightChanged: {
        if (!monitor.compactMode && height >= 540) {
            winSettings.normalHeight = height
        }
        Qt.callLater(syncBlur)
    }

    Connections {
        target: monitor
        function onCompactModeChanged() {
            if (monitor.compactMode) {
                win.width = 650
                win.height = 192
            } else {
                win.width = Math.max(820, winSettings.normalWidth)
                win.height = Math.max(580, winSettings.normalHeight)
            }
            Qt.callLater(win.syncBlur)
        }
    }

    // Fundo Liquid Glass translúcido com blur nativo do compositor
    Rectangle {
        id: rootGlass
        anchors.fill: parent
        color: Qt.rgba(0.075, 0.082, 0.115, 0.84)
        border.color: Qt.rgba(1, 1, 1, 0.14)
        border.width: 1

        // Reflexo especular superior Liquid Glass
        Rectangle {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: 90
            gradient: Gradient {
                orientation: Gradient.Vertical
                GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, 0.05) }
                GradientStop { position: 1.0; color: Qt.rgba(1, 1, 1, 0.0) }
            }
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 12
            spacing: 10

            // ─────── BARRA SUPERIOR ───────
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 46
                radius: 14
                color: Qt.rgba(1, 1, 1, 0.07)
                border.color: Qt.rgba(1, 1, 1, 0.14)
                border.width: 1

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    spacing: 10

                    Image {
                        source: "qrc:/icons/agildomonitor.png"
                        Layout.preferredWidth: 24
                        Layout.preferredHeight: 24
                        sourceSize: Qt.size(48, 48)
                        smooth: true
                    }

                    Text {
                        text: "Agildo Monitor"
                        color: "#FFFFFF"
                        font.pixelSize: 14
                        font.weight: Font.Bold
                    }

                    Text {
                        visible: !monitor.compactMode
                        text: "•  " + monitor.systemLabel
                        color: "#7AA2F7"
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }

                    Item { visible: monitor.compactMode; Layout.fillWidth: true }

                    // Uptime
                    Rectangle {
                        visible: !monitor.compactMode
                        implicitWidth: upLbl.implicitWidth + 16
                        implicitHeight: 26
                        radius: 13
                        color: Qt.rgba(0.88, 0.69, 0.41, 0.14)
                        border.color: Qt.rgba(0.88, 0.69, 0.41, 0.35)
                        border.width: 1

                        Text {
                            id: upLbl
                            anchors.centerIn: parent
                            text: "Ligado há " + monitor.uptimeText
                            color: "#E0AF68"
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                            font.features: ({ "tnum": 1 })
                        }
                    }

                    // Relógio ao vivo
                    Text {
                        text: monitor.clockText
                        color: "#4ADE80"
                        font.pixelSize: 17
                        font.weight: Font.Bold
                        font.features: ({ "tnum": 1 })
                    }

                    // Seletor de taxa de atualização (1s / 2s)
                    Rectangle {
                        visible: !monitor.compactMode
                        implicitWidth: rateLbl.implicitWidth + 14
                        implicitHeight: 28
                        radius: 14
                        color: rateMa.containsMouse ? Qt.rgba(1, 1, 1, 0.16) : Qt.rgba(1, 1, 1, 0.08)
                        border.color: Qt.rgba(1, 1, 1, 0.14)
                        border.width: 1

                        Text {
                            id: rateLbl
                            anchors.centerIn: parent
                            text: (monitor.pollIntervalMs / 1000).toFixed(monitor.pollIntervalMs % 1000 === 0 ? 0 : 1) + "s"
                            color: Qt.rgba(1, 1, 1, 0.85)
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                            font.features: ({ "tnum": 1 })
                        }

                        MouseArea {
                            id: rateMa
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: monitor.pollIntervalMs = (monitor.pollIntervalMs <= 1000) ? 2000 : 1000
                        }

                        ToolTip.visible: rateMa.containsMouse
                        ToolTip.delay: 350
                        ToolTip.text: "Alternar intervalo de atualização (1s / 2s)"
                    }

                    // Botão Modo Compacto / Expandir
                    Rectangle {
                        implicitWidth: 30
                        implicitHeight: 28
                        radius: 10
                        color: compactMa.containsMouse ? Qt.rgba(1, 1, 1, 0.18) : Qt.rgba(1, 1, 1, 0.09)
                        border.color: Qt.rgba(1, 1, 1, 0.15)
                        border.width: 1

                        Kirigami.Icon {
                            anchors.centerIn: parent
                            source: monitor.compactMode ? "view-fullscreen-symbolic" : "view-restore-symbolic"
                            implicitWidth: 14
                            implicitHeight: 14
                            isMask: true
                            color: "#9ECE6A"
                        }

                        MouseArea {
                            id: compactMa
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: monitor.compactMode = !monitor.compactMode
                        }

                        ToolTip.visible: compactMa.containsMouse
                        ToolTip.delay: 350
                        ToolTip.text: monitor.compactMode ? "Expandir painel completo" : "Alternar Modo Compacto"
                    }

                    // Botão Menu (•••)
                    Rectangle {
                        implicitWidth: 30
                        implicitHeight: 28
                        radius: 10
                        color: (win.optionsMenuOpen || menuMa.containsMouse) ? Qt.rgba(1, 1, 1, 0.18) : Qt.rgba(1, 1, 1, 0.09)
                        border.color: Qt.rgba(1, 1, 1, 0.15)
                        border.width: 1

                        Kirigami.Icon {
                            anchors.centerIn: parent
                            source: "overflow-menu"
                            implicitWidth: 15
                            implicitHeight: 15
                            isMask: true
                            color: "#FFFFFF"
                        }

                        MouseArea {
                            id: menuMa
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: win.optionsMenuOpen = !win.optionsMenuOpen
                        }
                    }
                }
            }

            // ─────── BANNER DE ATUALIZAÇÃO (ASSÍNCRONO, NÃO TRAVA A GUI) ───────
            Rectangle {
                visible: monitor.updateStatusText.length > 0 && !monitor.compactMode
                Layout.fillWidth: true
                implicitHeight: 34
                radius: 11
                color: monitor.updateAvailable ? Qt.rgba(0.22, 0.65, 0.95, 0.22) : Qt.rgba(1, 1, 1, 0.08)
                border.color: monitor.updateAvailable ? "#38BDF8" : Qt.rgba(1, 1, 1, 0.16)
                border.width: 1

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 10
                    spacing: 10

                    Text {
                        text: monitor.updateStatusText
                        color: "#FFFFFF"
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                    }

                    Rectangle {
                        visible: monitor.updateAvailable
                        implicitWidth: dlLbl.implicitWidth + 16
                        implicitHeight: 22
                        radius: 11
                        color: "#38BDF8"
                        Text {
                            id: dlLbl
                            anchors.centerIn: parent
                            text: "Baixar Release"
                            color: "#0F172A"
                            font.pixelSize: 11
                            font.bold: true
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: monitor.openReleasesPage()
                        }
                    }

                    Kirigami.Icon {
                        source: "dialog-close"
                        implicitWidth: 14
                        implicitHeight: 14
                        isMask: true
                        color: Qt.rgba(1, 1, 1, 0.72)
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: monitor.dismissUpdateBanner()
                        }
                    }
                }
            }

            // ─────── GRADE 3×2 DE HARDWARE (OU 3×1 NO MODO COMPACTO) ───────
            GridLayout {
                Layout.fillWidth: true
                columns: 3
                columnSpacing: 10
                rowSpacing: 10

                // 1. CPU
                MetricCard {
                    compact: monitor.compactMode
                    title: "PROCESSADOR"
                    iconName: "speedometer-symbolic"
                    accentColor: win.tempColor(monitor.cpuTempC, "#7AA2F7")
                    headline: monitor.cpuPercent.toFixed(1) + "%"
                    badgeText: monitor.hasCpuTemp ? (Math.round(monitor.cpuTempC) + "°C") : ""
                    subtitle: monitor.cpuName
                    detailLine: monitor.cpuFreqMhz > 0 ? ("Frequência média: " + (monitor.cpuFreqMhz / 1000.0).toFixed(2) + " GHz") : ""
                    progress: monitor.cpuPercent / 100.0
                    historyPoints: monitor.cpuHistory
                }

                // 2. GPU (com Hotspot + VRAM + Watts + RPM + MHz!)
                MetricCard {
                    compact: monitor.compactMode
                    title: "PLACA DE VÍDEO"
                    iconName: "computer-symbolic"
                    accentColor: win.tempColor(Math.max(monitor.gpuEdgeTempC, monitor.gpuHotspotTempC), "#BB9AF7")
                    headline: monitor.hasGpu ? (monitor.gpuPercent.toFixed(0) + "%") : "--"
                    badgeText: monitor.hasGpu && monitor.gpuEdgeTempC > 0
                               ? (Math.round(monitor.gpuEdgeTempC) + "°C"
                                  + (monitor.gpuHotspotTempC > 0 ? (" · Hot " + Math.round(monitor.gpuHotspotTempC) + "°") : ""))
                               : ""
                    subtitle: {
                        if (!monitor.hasGpu) return "GPU não detectada"
                        var s = monitor.gpuName
                        if (monitor.hasGpuVram) {
                            s += "  ·  " + monitor.gpuVramUsedGb.toFixed(1) + "/" + monitor.gpuVramTotalGb.toFixed(0) + " GB"
                        }
                        return s
                    }
                    detailLine: {
                        var parts = []
                        if (monitor.hasGpuPower) parts.push(monitor.gpuPowerWatts.toFixed(0) + " W")
                        if (monitor.gpuClockMhz > 0) parts.push(monitor.gpuClockMhz + " MHz")
                        if (monitor.hasGpuFan) parts.push(monitor.gpuFanRpm > 0 ? (monitor.gpuFanRpm + " RPM") : "Fan 0 RPM")
                        if (monitor.gpuMemTempC > 0) parts.push("Mem " + Math.round(monitor.gpuMemTempC) + "°C")
                        return parts.join("  ·  ")
                    }
                    progress: monitor.gpuPercent / 100.0
                    historyPoints: monitor.gpuHistory
                }

                // 3. RAM + Swap
                MetricCard {
                    compact: monitor.compactMode
                    title: "MEMÓRIA RAM"
                    iconName: "dialog-memory-symbolic"
                    accentColor: monitor.ramPercent >= 88 ? "#FF5C5C" : "#E0AF68"
                    headline: monitor.ramPercent.toFixed(1) + "%"
                    badgeText: monitor.ramUsedGb.toFixed(1) + " / " + monitor.ramTotalGb.toFixed(1) + " GB"
                    subtitle: "Disponível: " + Math.max(0, monitor.ramTotalGb - monitor.ramUsedGb).toFixed(1) + " GB"
                    detailLine: monitor.hasSwap
                                ? ("Swap: " + monitor.swapUsedGb.toFixed(1) + " / " + monitor.swapTotalGb.toFixed(1) + " GB (" + Math.round(monitor.swapPercent) + "%)")
                                : "Swap inativa"
                    progress: monitor.ramPercent / 100.0
                    historyPoints: monitor.ramHistory
                }

                // 4. Disco + NVMe
                MetricCard {
                    visible: !monitor.compactMode
                    title: "DISCO (" + (monitor.diskMount === "/" ? "Raiz" : monitor.diskMount) + ")"
                    iconName: "drive-harddisk-symbolic"
                    accentColor: monitor.diskPercent >= 90 ? "#FF5C5C" : "#9ECE6A"
                    headline: monitor.diskPercent.toFixed(1) + "%"
                    badgeText: monitor.hasNvmeTemp ? ("NVMe " + Math.round(monitor.nvmeTempC) + "°C") : ""
                    subtitle: "Livre: " + monitor.diskFreeGb.toFixed(0) + " GB  ·  Total: " + monitor.diskTotalGb.toFixed(0) + " GB"
                    detailLine: monitor.secondaryDiskLabel
                    progress: monitor.diskPercent / 100.0
                    historyPoints: []
                }

                // 5. Download
                MetricCard {
                    visible: !monitor.compactMode
                    title: "DOWNLOAD"
                    iconName: "cloud-download-symbolic"
                    accentColor: "#4ADE80"
                    headline: monitor.netDownText
                    badgeText: "Sessão: " + monitor.netTotalDownText
                    subtitle: "Taxa em tempo real (dt exato)"
                    showProgress: false
                    historyPoints: monitor.netDownHistory
                }

                // 6. Upload
                MetricCard {
                    visible: !monitor.compactMode
                    title: "UPLOAD"
                    iconName: "cloud-upload-symbolic"
                    accentColor: "#38BDF8"
                    headline: monitor.netUpText
                    badgeText: "Sessão: " + monitor.netTotalUpText
                    subtitle: "Taxa em tempo real (dt exato)"
                    showProgress: false
                    historyPoints: monitor.netUpHistory
                }
            }

            // ─────── USO POR NÚCLEO ───────
            CoreGridCard {
                visible: !monitor.compactMode && monitor.cpuCorePercents.length > 0
                corePercents: monitor.cpuCorePercents
            }

            // ─────── GERENCIADOR DE PROCESSOS ───────
            ProcessManagerCard {
                visible: !monitor.compactMode
                monitorBackend: monitor
                onKillRequested: (procData) => win.pendingKillProc = procData
            }
        }

        // ─────── TOAST DE FEEDBACK ───────
        Rectangle {
            visible: win.toastMessage.length > 0
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 18
            z: 200
            implicitWidth: toastLbl.implicitWidth + 28
            implicitHeight: 34
            radius: 17
            color: win.toastIsError ? Qt.rgba(0.85, 0.22, 0.22, 0.94) : Qt.rgba(0.12, 0.16, 0.24, 0.95)
            border.color: win.toastIsError ? "#FF8A80" : Qt.rgba(1, 1, 1, 0.22)
            border.width: 1

            Text {
                id: toastLbl
                anchors.centerIn: parent
                text: win.toastMessage
                color: "#FFFFFF"
                font.pixelSize: 12
                font.weight: Font.Medium
            }
        }

        // ─────── MENU POPOVER (•••) ───────
        MouseArea {
            anchors.fill: parent
            z: 240
            visible: win.optionsMenuOpen
            enabled: win.optionsMenuOpen
            onClicked: win.optionsMenuOpen = false
        }

        Rectangle {
            visible: win.optionsMenuOpen
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.topMargin: 60
            anchors.rightMargin: 14
            z: 245
            width: 224
            implicitHeight: optMenuCol.implicitHeight + 14
            radius: 14
            color: Qt.rgba(0.10, 0.11, 0.16, 0.96)
            border.color: Qt.rgba(1, 1, 1, 0.22)
            border.width: 1

            ColumnLayout {
                id: optMenuCol
                anchors.fill: parent
                anchors.margins: 7
                spacing: 3

                MenuRow {
                    iconName: "view-refresh-symbolic"
                    label: "Atualizar agora"
                    onTriggered: {
                        monitor.refreshNow()
                        win.optionsMenuOpen = false
                    }
                }
                MenuRow {
                    iconName: "download"
                    label: "Verificar atualizações"
                    onTriggered: {
                        monitor.checkForUpdates()
                        win.optionsMenuOpen = false
                    }
                }
                MenuRow {
                    iconName: "help-about-symbolic"
                    label: "Sobre o Agildo Monitor"
                    onTriggered: {
                        win.optionsMenuOpen = false
                        win.aboutDialogOpen = true
                    }
                }
                Rectangle {
                    Layout.fillWidth: true
                    height: 1
                    color: Qt.rgba(1, 1, 1, 0.12)
                }
                MenuRow {
                    iconName: "application-exit"
                    label: "Sair"
                    destructive: true
                    onTriggered: Qt.quit()
                }
            }
        }

        // ─────── MODAL CONFIRMAR ENCERRAMENTO (SIGTERM / SIGKILL) ───────
        Rectangle {
            visible: win.pendingKillProc !== null
            anchors.fill: parent
            z: 300
            color: Qt.rgba(0, 0, 0, 0.55)

            MouseArea {
                anchors.fill: parent
                onClicked: win.pendingKillProc = null
            }

            Rectangle {
                anchors.centerIn: parent
                width: 390
                implicitHeight: killCol.implicitHeight + 32
                radius: 18
                color: Qt.rgba(0.11, 0.12, 0.17, 0.97)
                border.color: Qt.rgba(1, 1, 1, 0.22)
                border.width: 1

                MouseArea { anchors.fill: parent }

                ColumnLayout {
                    id: killCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 16
                    spacing: 12

                    Text {
                        text: "Encerrar processo?"
                        color: "#FFFFFF"
                        font.pixelSize: 16
                        font.weight: Font.Bold
                    }

                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: Qt.rgba(1, 1, 1, 0.80)
                        font.pixelSize: 13
                        text: win.pendingKillProc
                              ? (String(win.pendingKillProc.name) + "  (PID " + win.pendingKillProc.pid + ")\n"
                                 + "CPU: " + win.pendingKillProc.cpuText + "  ·  RAM: " + win.pendingKillProc.memText)
                              : ""
                    }

                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: Qt.rgba(1, 1, 1, 0.55)
                        font.pixelSize: 11
                        text: "Use SIGTERM para fechar com segurança ou SIGKILL se o aplicativo estiver travado."
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        DialogPillButton {
                            label: "Cancelar"
                            fillColor: Qt.rgba(1, 1, 1, 0.10)
                            onClicked: win.pendingKillProc = null
                        }
                        DialogPillButton {
                            label: "SIGTERM"
                            fillColor: "#D97706"
                            onClicked: {
                                const r = monitor.terminateProcess(win.pendingKillProc.pid, false)
                                win.pendingKillProc = null
                                win.showToast(r.message || "", !r.ok)
                            }
                        }
                        DialogPillButton {
                            label: "Forçar (SIGKILL)"
                            fillColor: "#DC2626"
                            onClicked: {
                                const r = monitor.terminateProcess(win.pendingKillProc.pid, true)
                                win.pendingKillProc = null
                                win.showToast(r.message || "", !r.ok)
                            }
                        }
                    }
                }
            }
        }

        // ─────── MODAL SOBRE ───────
        Rectangle {
            visible: win.aboutDialogOpen
            anchors.fill: parent
            z: 300
            color: Qt.rgba(0, 0, 0, 0.55)

            MouseArea {
                anchors.fill: parent
                onClicked: win.aboutDialogOpen = false
            }

            Rectangle {
                anchors.centerIn: parent
                width: 360
                implicitHeight: aboutCol.implicitHeight + 32
                radius: 18
                color: Qt.rgba(0.11, 0.12, 0.17, 0.97)
                border.color: Qt.rgba(1, 1, 1, 0.22)
                border.width: 1

                MouseArea { anchors.fill: parent }

                ColumnLayout {
                    id: aboutCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 16
                    spacing: 10

                    RowLayout {
                        spacing: 10
                        Image {
                            source: "qrc:/icons/agildomonitor.png"
                            Layout.preferredWidth: 42
                            Layout.preferredHeight: 42
                            sourceSize: Qt.size(84, 84)
                            smooth: true
                        }
                        ColumnLayout {
                            spacing: 2
                            Text {
                                text: "Agildo Monitor"
                                color: "#FFFFFF"
                                font.pixelSize: 16
                                font.weight: Font.Bold
                            }
                            Text {
                                text: "Versão " + monitor.appVersion + "  •  C++20 / Qt6 / QML"
                                color: "#7AA2F7"
                                font.pixelSize: 12
                                font.weight: Font.Medium
                            }
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: Qt.rgba(1, 1, 1, 0.78)
                        font.pixelSize: 12
                        text: monitor.systemLabel + "\nDesenvolvido por Agildo Gomes."
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        DialogPillButton {
                            label: "GitHub"
                            fillColor: Qt.rgba(1, 1, 1, 0.12)
                            onClicked: monitor.openProjectHomepage()
                        }
                        DialogPillButton {
                            label: "Fechar"
                            fillColor: "#38BDF8"
                            textColor: "#0F172A"
                            onClicked: win.aboutDialogOpen = false
                        }
                    }
                }
            }
        }
    }

    component MenuRow: Rectangle {
        id: mr
        required property string iconName
        required property string label
        property bool destructive: false
        signal triggered()

        Layout.fillWidth: true
        implicitHeight: 30
        radius: 8
        color: mrMa.containsMouse
               ? (mr.destructive ? Qt.rgba(0.9, 0.25, 0.25, 0.28) : Qt.rgba(1, 1, 1, 0.14))
               : "transparent"

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            spacing: 8

            Kirigami.Icon {
                source: mr.iconName
                implicitWidth: 14
                implicitHeight: 14
                isMask: true
                color: mr.destructive ? "#FF8A80" : "#ECEFF4"
            }
            Text {
                text: mr.label
                color: mr.destructive ? "#FF8A80" : "#FFFFFF"
                font.pixelSize: 12
                Layout.fillWidth: true
            }
        }

        MouseArea {
            id: mrMa
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: mr.triggered()
        }
    }

    component DialogPillButton: Rectangle {
        id: dpBtn
        required property string label
        required property color fillColor
        property color textColor: "#FFFFFF"
        signal clicked()

        Layout.fillWidth: true
        implicitHeight: 32
        radius: 10
        color: dpMa.containsMouse ? Qt.lighter(dpBtn.fillColor, 1.12) : dpBtn.fillColor

        Text {
            anchors.centerIn: parent
            text: dpBtn.label
            color: dpBtn.textColor
            font.pixelSize: 12
            font.weight: Font.DemiBold
        }

        MouseArea {
            id: dpMa
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: dpBtn.clicked()
        }
    }
}
