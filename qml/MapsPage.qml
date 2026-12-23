import QtQuick 2.4

Item {
    id: mapsPage
    anchors.fill: parent
    clip: true

    Image {
        anchors.fill: parent
        source: Maps.mapImageUrl
        cache: false
        asynchronous: false
    }

    MouseArea {
        anchors.fill: parent
        property real lastX: 0
        property real lastY: 0

        onPressed: {
            lastX = mouse.x
            lastY = mouse.y
        }
        onPositionChanged: {
            if (pressed) {
                var dx = mouse.x - lastX
                var dy = mouse.y - lastY
                lastX = mouse.x
                lastY = mouse.y
                Maps.panBy(dx, dy)
            }
        }
    }

    // Top-left GPS & coords pill
    Rectangle {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.topMargin: 12
        anchors.leftMargin: 12
        height: 32
        width: gpsInfoRow.width + 22
        radius: 16
        color: "#d80e151f"
        border.width: 1
        border.color: "#233344"

        Row {
            id: gpsInfoRow
            anchors.centerIn: parent
            spacing: 8

            Rectangle {
                width: 8; height: 8; radius: 4
                anchors.verticalCenter: parent.verticalCenter
                color: Maps.hasFix ? "#b5e3d4" : "#f0c475"
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: Maps.gpsSource + "  ·  " + Maps.coordsText + "  ·  Z" + Maps.zoom
                color: "#edf4f3"
                font.family: "Tahoma"
                font.pixelSize: 12
                font.bold: true
            }
        }
    }

    // Right-edge floating controls
    Column {
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.rightMargin: 12
        anchors.topMargin: 12
        spacing: 8

        Repeater {
            model: [
                { label: "⌖", action: "recenter", active: Maps.followGps },
                { label: "+", action: "in", active: false },
                { label: "−", action: "out", active: false },
                { label: Maps.darkStyle ? "NOC" : "DIA", action: "style", active: false }
            ]

            Rectangle {
                width: 44
                height: 44
                radius: 12
                color: modelData.active ? "#1c2c3b" : (ctlHit.pressed ? "#1c2c3b" : "#d80e151f")
                border.width: 1
                border.color: modelData.active ? "#b5e3d4" : "#233344"

                Text {
                    anchors.centerIn: parent
                    text: modelData.label
                    color: modelData.active ? "#b5e3d4" : "#edf4f3"
                    font.family: "Tahoma"
                    font.pixelSize: modelData.action === "style" ? 11 : 20
                    font.bold: true
                }

                MouseArea {
                    id: ctlHit
                    anchors.fill: parent
                    onClicked: {
                        if (modelData.action === "recenter") Maps.recenter()
                        else if (modelData.action === "in") Maps.zoomIn()
                        else if (modelData.action === "out") Maps.zoomOut()
                        else if (modelData.action === "style") Maps.toggleStyle()
                    }
                }
            }
        }
    }

    // Bottom-right speedometer & heading pill
    Rectangle {
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        anchors.bottomMargin: 12
        anchors.rightMargin: 12
        height: 42
        width: spdRow.width + 24
        radius: 14
        color: "#d80e151f"
        border.width: 1
        border.color: "#233344"

        Row {
            id: spdRow
            anchors.centerIn: parent
            spacing: 10

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: Math.round(Maps.speedKmh) + " km/h"
                color: "#b5e3d4"
                font.family: "Tahoma"
                font.pixelSize: 16
                font.bold: true
            }

            Rectangle {
                width: 1; height: 18
                anchors.verticalCenter: parent.verticalCenter
                color: "#28394a"
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: Maps.headingText
                color: "#edf4f3"
                font.family: "Tahoma"
                font.pixelSize: 13
                font.bold: true
            }
        }
    }
}
