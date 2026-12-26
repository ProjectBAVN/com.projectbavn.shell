import QtQuick 2.4

Item {
    id: homeRoot
    anchors.fill: parent

    GridView {
        id: grid
        anchors.fill: parent
        anchors.leftMargin: 22
        anchors.rightMargin: 22
        anchors.topMargin: 28
        anchors.bottomMargin: 20
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        cellWidth: Math.floor(width / 4)
        cellHeight: 184
        model: Shell.apps

        delegate: Item {
            width: grid.cellWidth
            height: grid.cellHeight

            Column {
                anchors.centerIn: parent
                spacing: 12

                Rectangle {
                    width: 82
                    height: 82
                    radius: 22
                    anchors.horizontalCenter: parent.horizontalCenter
                    scale: tileHit.pressed ? 0.90 : 1.0
                    Behavior on scale { NumberAnimation { duration: 90 } }

                    gradient: Gradient {
                        GradientStop { position: 0.0; color: modelData.colorTop }
                        GradientStop { position: 1.0; color: modelData.colorBottom }
                    }

                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 1
                        height: parent.height * 0.45
                        radius: 20
                        color: "#22ffffff"
                    }

                    Canvas {
                        width: 40
                        height: 40
                        anchors.centerIn: parent
                        property string iconType: modelData.iconType
                        property int tick: Shell.repaintTick
                        onIconTypeChanged: requestPaint()
                        onTickChanged: requestPaint()
                        onPaint: {
                            var ctx = getContext("2d")
                            ctx.clearRect(0, 0, width, height)
                            ctx.strokeStyle = "#ffffff"
                            ctx.fillStyle = "#ffffff"
                            ctx.lineWidth = 2.6
                            ctx.lineCap = "round"
                            ctx.lineJoin = "round"

                            if (iconType === "radio") {
                                ctx.beginPath(); ctx.arc(20, 26, 3, 0, Math.PI * 2); ctx.fill()
                                ctx.beginPath(); ctx.arc(20, 26, 9, -Math.PI * 0.8, -Math.PI * 0.2); ctx.stroke()
                                ctx.beginPath(); ctx.arc(20, 26, 15, -Math.PI * 0.8, -Math.PI * 0.2); ctx.stroke()
                            } else if (iconType === "spotify") {
                                ctx.beginPath(); ctx.arc(20, 32, 18, -2.25, -0.9); ctx.stroke()
                                ctx.beginPath(); ctx.arc(20, 32, 12.5, -2.2, -0.95); ctx.stroke()
                                ctx.beginPath(); ctx.arc(20, 32, 7.2, -2.15, -1.0); ctx.stroke()
                            } else if (iconType === "media") {
                                ctx.beginPath()
                                ctx.moveTo(15, 11); ctx.lineTo(31, 20); ctx.lineTo(15, 29)
                                ctx.closePath(); ctx.fill()
                            } else if (iconType === "nav") {
                                ctx.beginPath()
                                ctx.moveTo(20, 7); ctx.lineTo(31, 31); ctx.lineTo(20, 25); ctx.lineTo(9, 31)
                                ctx.closePath(); ctx.fill()
                            } else if (iconType === "phone") {
                                ctx.beginPath()
                                ctx.moveTo(12, 10); ctx.lineTo(17, 10); ctx.lineTo(19, 16); ctx.lineTo(15.5, 18.5)
                                ctx.quadraticCurveTo(18, 22, 21.5, 24.5)
                                ctx.lineTo(24, 21); ctx.lineTo(30, 23); ctx.lineTo(30, 28)
                                ctx.quadraticCurveTo(12, 30, 12, 10); ctx.fill()
                            } else if (iconType === "eco") {
                                ctx.beginPath()
                                ctx.moveTo(10, 29)
                                ctx.quadraticCurveTo(10, 10, 30, 10)
                                ctx.quadraticCurveTo(30, 29, 10, 29)
                                ctx.stroke()
                                ctx.beginPath()
                                ctx.moveTo(10, 29); ctx.lineTo(23, 17); ctx.stroke()
                            } else if (iconType === "settings") {
                                ctx.beginPath(); ctx.arc(20, 20, 6.5, 0, Math.PI * 2); ctx.stroke()
                                for (var i = 0; i < 8; i++) {
                                    var a = i * Math.PI / 4
                                    ctx.beginPath()
                                    ctx.moveTo(20 + Math.cos(a) * 10, 20 + Math.sin(a) * 10)
                                    ctx.lineTo(20 + Math.cos(a) * 14, 20 + Math.sin(a) * 14)
                                    ctx.stroke()
                                }
                            } else if (iconType === "link") {
                                ctx.beginPath(); ctx.arc(15, 20, 6, Math.PI * 0.5, Math.PI * 1.5); ctx.stroke()
                                ctx.beginPath(); ctx.arc(25, 20, 6, -Math.PI * 0.5, Math.PI * 0.5); ctx.stroke()
                                ctx.beginPath(); ctx.moveTo(14, 20); ctx.lineTo(26, 20); ctx.stroke()
                            } else if (iconType === "wifi") {
                                ctx.beginPath(); ctx.arc(20, 29, 2.5, 0, Math.PI * 2); ctx.fill()
                                ctx.beginPath(); ctx.arc(20, 29, 8.5, -Math.PI * 0.78, -Math.PI * 0.22); ctx.stroke()
                                ctx.beginPath(); ctx.arc(20, 29, 15, -Math.PI * 0.78, -Math.PI * 0.22); ctx.stroke()
                            } else if (iconType === "obd") {
                                ctx.beginPath(); ctx.arc(20, 23, 12, Math.PI * 0.85, Math.PI * 2.15); ctx.stroke()
                                ctx.beginPath(); ctx.moveTo(20, 23); ctx.lineTo(27, 15); ctx.stroke()
                                ctx.beginPath(); ctx.arc(20, 23, 2.5, 0, Math.PI * 2); ctx.fill()
                            } else if (iconType === "homebrew") {
                                ctx.beginPath()
                                ctx.moveTo(20, 8); ctx.lineTo(31, 14); ctx.lineTo(31, 26)
                                ctx.lineTo(20, 32); ctx.lineTo(9, 26); ctx.lineTo(9, 14)
                                ctx.closePath(); ctx.stroke()
                                ctx.beginPath()
                                ctx.moveTo(9, 14); ctx.lineTo(20, 20); ctx.lineTo(31, 14)
                                ctx.moveTo(20, 20); ctx.lineTo(20, 32); ctx.stroke()
                            } else {
                                ctx.strokeRect(10, 10, 8, 8)
                                ctx.strokeRect(22, 10, 8, 8)
                                ctx.strokeRect(10, 22, 8, 8)
                                ctx.strokeRect(22, 22, 8, 8)
                            }
                        }
                    }
                }

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: modelData.title
                    color: "#edf4f3"
                    font.family: "Tahoma"
                    font.pixelSize: 13
                    font.bold: true
                }
            }

            MouseArea {
                id: tileHit
                anchors.fill: parent
                onClicked: {
                    if (modelData.internalPage && modelData.internalPage.length > 0)
                        Shell.openPage(modelData.internalPage)
                    else
                        Shell.launchExternalApp(modelData.appId)
                }
            }
        }
    }
}
