import QtQuick 2.4
import QtQuick.Window 2.0

Window {
    id: barRoot
    width: 800
    height: 48
    visible: StatusBar.barVisible
    flags: Qt.FramelessWindowHint
    color: "#0b1017"

    property color ink: "#edf4f3"
    property color mutedInk: "#8a9ba8"
    property color mint: "#b5e3d4"
    property string face: "Tahoma"

    function toastAccent(kind) {
        if (kind === "error")
            return "#ff4d5a"
        if (kind === "ok")
            return "#35d07f"
        if (kind === "warn")
            return "#f0c475"
        return "#2d9cdb"
    }

    Rectangle {
        anchors.fill: parent
        color: "#0b1017"

        Text {
            anchors.left: parent.left
            anchors.leftMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            text: StatusBar.clockText
            color: barRoot.ink
            font.family: barRoot.face
            font.pixelSize: 16
            font.bold: true
        }

        Rectangle {
            visible: StatusBar.toastVisible
            anchors.centerIn: parent
            height: 30
            width: Math.min(480, toastRow.implicitWidth + 24)
            radius: 15
            color: "#15202e"
            border.width: 1
            border.color: barRoot.toastAccent(StatusBar.toastType)

            Row {
                id: toastRow
                anchors.centerIn: parent
                spacing: 8

                Rectangle {
                    width: 8
                    height: 8
                    radius: 4
                    anchors.verticalCenter: parent.verticalCenter
                    color: barRoot.toastAccent(StatusBar.toastType)
                }

                Text {
                    text: StatusBar.toastBody.length > 0
                              ? (StatusBar.toastTitle + " · " + StatusBar.toastBody)
                              : StatusBar.toastTitle
                    color: barRoot.ink
                    font.family: barRoot.face
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    width: Math.min(430, implicitWidth)
                }
            }
        }

        Row {
            anchors.right: parent.right
            anchors.rightMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            spacing: 8

            Rectangle {
                width: 8
                height: 8
                radius: 4
                anchors.verticalCenter: parent.verticalCenter
                color: StatusBar.netConnected ? barRoot.mint : "#64748b"
            }

            Text {
                text: StatusBar.netLabel
                color: StatusBar.netConnected ? barRoot.ink : barRoot.mutedInk
                font.family: barRoot.face
                font.pixelSize: 13
            }
        }

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: "#1e2a38"
        }
    }
}
