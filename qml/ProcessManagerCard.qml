import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// Gerenciador de Processos nativo sem recriação de widgets: ListView leve com busca e encerramento seguro.
Rectangle {
    id: procCard

    required property var monitorBackend
    signal killRequested(var procData)

    Layout.fillWidth: true
    Layout.fillHeight: true
    Layout.minimumHeight: 210
    radius: 16
    color: Qt.rgba(1.0, 1.0, 1.0, 0.065)
    border.color: Qt.rgba(1.0, 1.0, 1.0, 0.14)
    border.width: 1
    clip: true

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 10

        // Topo: título + total de processos + busca em pílula
        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            Kirigami.Icon {
                source: "system-run-symbolic"
                implicitWidth: 15
                implicitHeight: 15
                isMask: true
                color: "#7AA2F7"
            }

            Text {
                text: "GERENCIADOR DE PROCESSOS"
                color: "#C0CAF5"
                font.pixelSize: 12
                font.weight: Font.Bold
            }

            Rectangle {
                implicitWidth: cntLbl.implicitWidth + 12
                implicitHeight: 20
                radius: 10
                color: Qt.rgba(1, 1, 1, 0.09)

                Text {
                    id: cntLbl
                    anchors.centerIn: parent
                    text: procCard.monitorBackend.totalProcessCount + " ativos"
                    color: Qt.rgba(1, 1, 1, 0.72)
                    font.pixelSize: 11
                    font.features: ({ "tnum": 1 })
                }
            }

            Item { Layout.fillWidth: true }

            // Pílula de busca (nome ou PID)
            Rectangle {
                Layout.preferredWidth: 230
                Layout.preferredHeight: 30
                radius: 15
                color: Qt.rgba(1, 1, 1, searchField.activeFocus ? 0.13 : 0.08)
                border.color: searchField.activeFocus ? "#7AA2F7" : Qt.rgba(1, 1, 1, 0.15)
                border.width: 1

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 8
                    spacing: 6

                    Kirigami.Icon {
                        source: "search"
                        implicitWidth: 13
                        implicitHeight: 13
                        isMask: true
                        color: Qt.rgba(1, 1, 1, 0.65)
                    }

                    TextInput {
                        id: searchField
                        Layout.fillWidth: true
                        text: procCard.monitorBackend.processFilter
                        onTextChanged: procCard.monitorBackend.processFilter = text
                        color: "#FFFFFF"
                        font.pixelSize: 12
                        selectByMouse: true
                        clip: true

                        Text {
                            text: "Buscar por nome ou PID…"
                            color: Qt.rgba(1, 1, 1, 0.48)
                            font: searchField.font
                            visible: searchField.text.length === 0
                        }
                    }

                    Kirigami.Icon {
                        source: "edit-clear"
                        implicitWidth: 13
                        implicitHeight: 13
                        isMask: true
                        color: Qt.rgba(1, 1, 1, 0.65)
                        visible: searchField.text.length > 0

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: searchField.text = ""
                        }
                    }
                }
            }
        }

        // Duas tabelas lado a lado: PROCESSADOR | MEMÓRIA RAM
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 10

            ProcessListColumn {
                headerTitle: "PROCESSADOR (TOP CPU)"
                accentColor: "#7AA2F7"
                mode: "cpu"
                modelDataList: procCard.monitorBackend.topCpuProcesses
                onTerminateClicked: (item) => procCard.killRequested(item)
            }

            ProcessListColumn {
                headerTitle: "MEMÓRIA PRIVADA (TOP RAM)"
                accentColor: "#E0AF68"
                mode: "ram"
                modelDataList: procCard.monitorBackend.topRamProcesses
                onTerminateClicked: (item) => procCard.killRequested(item)
            }
        }
    }

    component ProcessListColumn: Rectangle {
        id: colBox
        required property string headerTitle
        required property color accentColor
        required property string mode
        required property var modelDataList
        signal terminateClicked(var item)

        Layout.fillWidth: true
        Layout.fillHeight: true
        radius: 12
        color: Qt.rgba(0.05, 0.06, 0.09, 0.55)
        border.color: Qt.rgba(1, 1, 1, 0.10)
        border.width: 1
        clip: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // Cabeçalho da coluna
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 28
                color: Qt.rgba(1, 1, 1, 0.06)

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 6

                    Text {
                        text: colBox.headerTitle
                        color: colBox.accentColor
                        font.pixelSize: 11
                        font.weight: Font.Bold
                        Layout.fillWidth: true
                    }

                    Text {
                        text: "PID"
                        color: Qt.rgba(1, 1, 1, 0.50)
                        font.pixelSize: 10
                        font.weight: Font.DemiBold
                        horizontalAlignment: Text.AlignRight
                        Layout.preferredWidth: 50
                    }

                    Text {
                        text: colBox.mode === "cpu" ? "CPU" : "RAM"
                        color: Qt.rgba(1, 1, 1, 0.65)
                        font.pixelSize: 10
                        font.weight: Font.Bold
                        horizontalAlignment: Text.AlignRight
                        Layout.preferredWidth: 64
                    }

                    Item { Layout.preferredWidth: 26 }
                }
            }

            ListView {
                id: lv
                Layout.fillWidth: true
                Layout.fillHeight: true
                model: colBox.modelDataList || []
                clip: true
                reuseItems: true
                boundsBehavior: Flickable.StopAtBounds

                ScrollBar.vertical: ScrollBar {
                    policy: ScrollBar.AsNeeded
                    width: 5
                    contentItem: Rectangle {
                        implicitWidth: 5
                        radius: 2.5
                        color: Qt.rgba(1, 1, 1, 0.30)
                    }
                }

                delegate: Rectangle {
                    id: rowRect
                    required property int index
                    required property var modelData

                    readonly property bool highUsage: colBox.mode === "cpu"
                        ? Number(modelData.cpuPercent) >= 20.0
                        : Number(modelData.memPercent) >= 12.0

                    width: lv.width
                    height: 30
                    color: rowMa.containsMouse
                           ? Qt.rgba(1, 1, 1, 0.09)
                           : (index % 2 === 1 ? Qt.rgba(1, 1, 1, 0.025) : "transparent")

                    MouseArea {
                        id: rowMa
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.NoButton
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 8
                        spacing: 6

                        Text {
                            text: String(rowRect.modelData.name || "")
                            color: rowRect.highUsage ? "#FF6B6B" : "#ECEFF4"
                            font.pixelSize: 12
                            font.weight: rowRect.highUsage ? Font.DemiBold : Font.Normal
                            elide: Text.ElideRight
                            Layout.fillWidth: true
                        }

                        Text {
                            text: String(rowRect.modelData.pid || "")
                            color: Qt.rgba(1, 1, 1, 0.45)
                            font.pixelSize: 11
                            font.features: ({ "tnum": 1 })
                            horizontalAlignment: Text.AlignRight
                            Layout.preferredWidth: 50
                        }

                        Text {
                            text: colBox.mode === "cpu"
                                  ? String(rowRect.modelData.cpuText || "0.0%")
                                  : String(rowRect.modelData.memText || "0 MB")
                            color: rowRect.highUsage ? "#FF6B6B" : colBox.accentColor
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                            font.features: ({ "tnum": 1 })
                            horizontalAlignment: Text.AlignRight
                            Layout.preferredWidth: 64
                        }

                        Rectangle {
                            implicitWidth: 24
                            implicitHeight: 20
                            radius: 6
                            color: killMa.containsMouse ? "#E53935" : Qt.rgba(0.90, 0.25, 0.25, 0.22)
                            border.color: killMa.containsMouse ? "#FF8A80" : Qt.rgba(0.90, 0.25, 0.25, 0.45)
                            border.width: 1

                            Kirigami.Icon {
                                anchors.centerIn: parent
                                source: "process-stop-symbolic"
                                implicitWidth: 12
                                implicitHeight: 12
                                isMask: true
                                color: "#FFFFFF"
                            }

                            MouseArea {
                                id: killMa
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: colBox.terminateClicked(rowRect.modelData)
                            }

                            ToolTip.visible: killMa.containsMouse
                            ToolTip.delay: 350
                            ToolTip.text: "Encerrar processo"
                        }
                    }
                }
            }
        }
    }
}
