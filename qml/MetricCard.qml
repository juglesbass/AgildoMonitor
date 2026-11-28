import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// Card Liquid Glass de hardware com sparkline suave, métricas secundárias e barra de progresso.
Rectangle {
    id: card

    required property string title
    required property string iconName
    required property color accentColor
    required property string headline
    property string subtitle: ""
    property string detailLine: ""
    property string badgeText: ""
    property real progress: 0.0
    property bool showProgress: true
    property var historyPoints: []
    property bool compact: false

    Layout.fillWidth: true
    implicitHeight: compact ? 114 : 156
    radius: 16
    color: Qt.rgba(1.0, 1.0, 1.0, 0.065)
    border.color: Qt.rgba(1.0, 1.0, 1.0, 0.14)
    border.width: 1
    clip: true

    // Brilho especular superior sutil
    Rectangle {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 1
        height: Math.round(parent.height * 0.28)
        radius: card.radius - 1
        gradient: Gradient {
            orientation: Gradient.Vertical
            GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, 0.06) }
            GradientStop { position: 1.0; color: Qt.rgba(1, 1, 1, 0.0) }
        }
    }

    // Sparkline suave em Canvas posicionado acima da barra de progresso
    Canvas {
        id: sparkCanvas
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.bottomMargin: card.showProgress ? 14 : 4
        height: card.compact ? 26 : 34
        visible: card.historyPoints && card.historyPoints.length >= 2
        opacity: 0.85

        readonly property var pts: card.historyPoints
        readonly property color lineClr: card.accentColor

        onPtsChanged: if (visible) requestPaint()
        onLineClrChanged: if (visible) requestPaint()
        onWidthChanged: if (visible) requestPaint()

        onPaint: {
            const ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)
            const data = sparkCanvas.pts
            if (!data || data.length < 2 || width <= 6 || height <= 6) return

            const n = data.length
            const stepX = width / (n - 1)
            const topPad = 4
            const usableH = height - topPad - 2

            ctx.beginPath()
            for (let i = 0; i < n; ++i) {
                const px = i * stepX
                const py = topPad + (1.0 - Math.max(0.0, Math.min(1.0, Number(data[i])))) * usableH
                if (i === 0) ctx.moveTo(px, py)
                else ctx.lineTo(px, py)
            }
            ctx.lineTo(width, height)
            ctx.lineTo(0, height)
            ctx.closePath()
            const grad = ctx.createLinearGradient(0, 0, 0, height)
            grad.addColorStop(0.0, Qt.rgba(sparkCanvas.lineClr.r, sparkCanvas.lineClr.g, sparkCanvas.lineClr.b, 0.26))
            grad.addColorStop(1.0, Qt.rgba(sparkCanvas.lineClr.r, sparkCanvas.lineClr.g, sparkCanvas.lineClr.b, 0.01))
            ctx.fillStyle = grad
            ctx.fill()

            ctx.beginPath()
            for (let j = 0; j < n; ++j) {
                const lx = j * stepX
                const ly = topPad + (1.0 - Math.max(0.0, Math.min(1.0, Number(data[j])))) * usableH
                if (j === 0) ctx.moveTo(lx, ly)
                else ctx.lineTo(lx, ly)
            }
            ctx.strokeStyle = Qt.rgba(sparkCanvas.lineClr.r, sparkCanvas.lineClr.g, sparkCanvas.lineClr.b, 0.82)
            ctx.lineWidth = 1.6
            ctx.stroke()
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: card.compact ? 10 : 13
        spacing: card.compact ? 3 : 5

        // Cabeçalho do card
        RowLayout {
            Layout.fillWidth: true
            spacing: 7

            Kirigami.Icon {
                source: card.iconName
                implicitWidth: 15
                implicitHeight: 15
                isMask: true
                color: card.accentColor
            }

            Text {
                text: card.title
                color: card.accentColor
                font.pixelSize: 12
                font.weight: Font.Bold
                Layout.fillWidth: true
                elide: Text.ElideRight
            }

            Rectangle {
                visible: card.badgeText.length > 0
                implicitWidth: badgeLbl.implicitWidth + 12
                implicitHeight: 20
                radius: 10
                color: Qt.rgba(card.accentColor.r, card.accentColor.g, card.accentColor.b, 0.18)
                border.color: Qt.rgba(card.accentColor.r, card.accentColor.g, card.accentColor.b, 0.42)
                border.width: 1

                Text {
                    id: badgeLbl
                    anchors.centerIn: parent
                    text: card.badgeText
                    color: "#FFFFFF"
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                    font.features: ({ "tnum": 1 })
                }
            }
        }

        // Valor principal grande em tabular numerals
        Text {
            text: card.headline
            color: "#FFFFFF"
            font.pixelSize: card.compact ? 20 : 24
            font.weight: Font.Bold
            font.features: ({ "tnum": 1 })
            elide: Text.ElideRight
            Layout.fillWidth: true
        }

        // Subtítulo (modelo / uso)
        Text {
            text: card.subtitle
            visible: text.length > 0
            color: Qt.rgba(1, 1, 1, 0.82)
            font.pixelSize: 12
            font.weight: Font.Medium
            font.features: ({ "tnum": 1 })
            elide: Text.ElideRight
            Layout.fillWidth: true
        }

        // Linha extra (Hotspot / Watts / Fan / Swap / NVMe)
        Text {
            text: card.detailLine
            visible: text.length > 0 && !card.compact
            color: Qt.rgba(1, 1, 1, 0.58)
            font.pixelSize: 11
            font.features: ({ "tnum": 1 })
            elide: Text.ElideRight
            Layout.fillWidth: true
        }

        Item { Layout.fillHeight: true }

        // Barra de progresso suave
        Rectangle {
            visible: card.showProgress
            Layout.fillWidth: true
            implicitHeight: 6
            radius: 3
            color: Qt.rgba(1, 1, 1, 0.12)

            Rectangle {
                width: Math.max(card.progress > 0.005 ? 5 : 0,
                                Math.round(parent.width * Math.max(0.0, Math.min(1.0, card.progress))))
                height: parent.height
                radius: parent.radius
                color: card.accentColor
                Behavior on width { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
            }
        }
    }
}
