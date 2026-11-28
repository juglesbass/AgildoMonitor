import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// Grade de uso por núcleo lógico da CPU em estilo Liquid Glass.
Rectangle {
    id: coreCard

    required property var corePercents
    property color baseAccent: "#38BDF8"

    Layout.fillWidth: true
    implicitHeight: Math.round(coreLayout.implicitHeight + 22)
    radius: 16
    color: Qt.rgba(1.0, 1.0, 1.0, 0.065)
    border.color: Qt.rgba(1.0, 1.0, 1.0, 0.14)
    border.width: 1

    function coreBarColor(pct) {
        if (pct >= 85) return "#FF5C5C"
        if (pct >= 60) return "#F59E0B"
        return coreCard.baseAccent
    }

    ColumnLayout {
        id: coreLayout
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 11
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            spacing: 7

            Kirigami.Icon {
                source: "speedometer-symbolic"
                implicitWidth: 14
                implicitHeight: 14
                isMask: true
                color: coreCard.baseAccent
            }

            Text {
                text: "USO POR NÚCLEO"
                color: coreCard.baseAccent
                font.pixelSize: 11
                font.weight: Font.Bold
                Layout.fillWidth: true
            }

            Text {
                text: coreCard.corePercents ? (coreCard.corePercents.length + " threads") : ""
                color: Qt.rgba(1, 1, 1, 0.56)
                font.pixelSize: 11
                font.features: ({ "tnum": 1 })
            }
        }

        GridLayout {
            Layout.fillWidth: true
            columns: coreCard.corePercents && coreCard.corePercents.length <= 8 ? coreCard.corePercents.length : 8
            columnSpacing: 8
            rowSpacing: 6

            Repeater {
                model: coreCard.corePercents || []

                delegate: ColumnLayout {
                    id: coreCell
                    required property int index
                    required property var modelData
                    readonly property real pct: Math.max(0, Math.min(100, Number(modelData)))

                    Layout.fillWidth: true
                    spacing: 3

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            text: (coreCell.index + 1) < 10 ? ("0" + (coreCell.index + 1)) : String(coreCell.index + 1)
                            color: Qt.rgba(1, 1, 1, 0.55)
                            font.pixelSize: 10
                            font.features: ({ "tnum": 1 })
                            Layout.fillWidth: true
                        }
                        Text {
                            text: Math.round(coreCell.pct) + "%"
                            color: Qt.rgba(1, 1, 1, 0.85)
                            font.pixelSize: 10
                            font.weight: Font.DemiBold
                            font.features: ({ "tnum": 1 })
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 6
                        radius: 3
                        color: Qt.rgba(1, 1, 1, 0.12)

                        Rectangle {
                            width: Math.max(coreCell.pct > 1 ? 3 : 0, Math.round(parent.width * (coreCell.pct / 100.0)))
                            height: parent.height
                            radius: parent.radius
                            color: coreCard.coreBarColor(coreCell.pct)
                            Behavior on width { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
                        }
                    }
                }
            }
        }
    }
}
