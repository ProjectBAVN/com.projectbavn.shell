import QtQuick 2.4
import QtQuick.Window 2.0

Window {
    id: root
    width: 800
    height: 480
    visible: true
    flags: Qt.FramelessWindowHint
    color: "transparent"

    property color ink: "#edf4f3"
    property color mutedInk: "#8a9ba8"
    property color mint: "#b5e3d4"
    property color amber: "#f0c475"
    property string face: "Tahoma"

    function pageSourceFor(pageId) {
        if (pageId === "maps")
            return "qrc:/qml/MapsPage.qml"
        if (pageId === "network")
            return "qrc:/qml/NetworkPage.qml"
        if (pageId === "settings")
            return "qrc:/qml/SettingsPage.qml"
        return "qrc:/qml/HomePage.qml"
    }

    Rectangle {
        anchors.fill: parent
        anchors.topMargin: Shell.topInset
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#0b1017" }
            GradientStop { position: 1.0; color: "#131c27" }
        }

        // Integrated Top Status Bar
        Rectangle {
            id: topBar
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: Shell.topInset === 0 ? 36 : 0
            visible: Shell.topInset === 0
            color: "#0c131d"
            z: 10

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: "#1e2a38"
            }

            Text {
                anchors.left: parent.left
                anchors.leftMargin: 16
                anchors.verticalCenter: parent.verticalCenter
                text: Shell.clockText
                color: root.ink
                font.family: root.face
                font.pixelSize: 15
                font.bold: true
            }

            Row {
                anchors.right: parent.right
                anchors.rightMargin: 16
                anchors.verticalCenter: parent.verticalCenter
                spacing: 14

                Rectangle {
                    width: 8
                    height: 8
                    radius: 4
                    anchors.verticalCenter: parent.verticalCenter
                    color: Maps.hasFix ? root.mint : root.amber
                    MouseArea {
                        anchors.fill: parent
                        anchors.margins: -6
                        onClicked: Shell.openPage("maps")
                    }
                }

                Rectangle {
                    width: 8
                    height: 8
                    radius: 4
                    anchors.verticalCenter: parent.verticalCenter
                    color: (Shell.usbNetIp.length > 0 || Shell.btNetIp.length > 0 || Net.connectedSsid.length > 0) ? root.mint : root.mutedInk
                    MouseArea {
                        anchors.fill: parent
                        anchors.margins: -6
                        onClicked: Shell.openPage("network")
                    }
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: Shell.usbNetIp.length > 0
                              ? "USB"
                              : (Shell.btNetIp.length > 0
                                     ? "BT"
                                     : (Net.connectedSsid.length > 0 ? Net.connectedSsid : "Sin red"))
                    color: (Shell.usbNetIp.length > 0 || Shell.btNetIp.length > 0 || Net.connectedSsid.length > 0) ? root.ink : root.mutedInk
                    font.family: root.face
                    font.pixelSize: 12
                    MouseArea {
                        anchors.fill: parent
                        anchors.margins: -4
                        onClicked: Shell.openPage("network")
                    }
                }
            }
        }

        // Left CarPlay-style vertical dock (68px): Home (top) + Settings (bottom)
        Rectangle {
            id: dock
            anchors.left: parent.left
            anchors.top: topBar.bottom
            anchors.bottom: parent.bottom
            width: 68
            color: "#0e151f"
            z: 8

            Rectangle {
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                width: 1
                color: "#1e2a38"
            }

            // Home button (top)
            Item {
                anchors.top: parent.top
                anchors.topMargin: 16
                anchors.horizontalCenter: parent.horizontalCenter
                width: 68
                height: 52
                property bool active: Shell.activePage === "home"

                Rectangle {
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    width: 3
                    height: 26
                    radius: 2
                    color: root.mint
                    visible: parent.active
                }

                Rectangle {
                    width: 44
                    height: 44
                    radius: 13
                    anchors.centerIn: parent
                    color: parent.active ? "#1c2c3b" : (homeHit.pressed ? "#182430" : "transparent")

                    Canvas {
                        width: 22
                        height: 22
                        anchors.centerIn: parent
                        property bool isActive: parent.parent.active
                        property int tick: Shell.repaintTick
                        onIsActiveChanged: requestPaint()
                        onTickChanged: requestPaint()
                        onPaint: {
                            var ctx = getContext("2d")
                            ctx.clearRect(0, 0, width, height)
                            ctx.fillStyle = isActive ? "#edf4f3" : "#8a9ba8"
                            ctx.fillRect(3, 3, 6.5, 6.5)
                            ctx.fillRect(12.5, 3, 6.5, 6.5)
                            ctx.fillRect(3, 12.5, 6.5, 6.5)
                            ctx.fillRect(12.5, 12.5, 6.5, 6.5)
                        }
                    }

                    MouseArea {
                        id: homeHit
                        anchors.fill: parent
                        onClicked: Shell.openPage("home")
                    }
                }
            }

            // Settings button (bottom)
            Item {
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 16
                anchors.horizontalCenter: parent.horizontalCenter
                width: 68
                height: 52
                property bool active: Shell.activePage === "settings"

                Rectangle {
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    width: 3
                    height: 26
                    radius: 2
                    color: root.mint
                    visible: parent.active
                }

                Rectangle {
                    width: 44
                    height: 44
                    radius: 13
                    anchors.centerIn: parent
                    color: parent.active ? "#1c2c3b" : (gearHit.pressed ? "#182430" : "transparent")

                    Canvas {
                        width: 22
                        height: 22
                        anchors.centerIn: parent
                        property bool isActive: parent.parent.active
                        property int tick: Shell.repaintTick
                        onIsActiveChanged: requestPaint()
                        onTickChanged: requestPaint()
                        onPaint: {
                            var ctx = getContext("2d")
                            ctx.clearRect(0, 0, width, height)
                            ctx.strokeStyle = isActive ? "#edf4f3" : "#8a9ba8"
                            ctx.lineWidth = 1.9
                            ctx.lineCap = "round"
                            ctx.beginPath()
                            ctx.arc(11, 11, 3.8, 0, Math.PI * 2)
                            ctx.stroke()
                            for (var i = 0; i < 8; i++) {
                                var a = i * Math.PI / 4
                                ctx.beginPath()
                                ctx.moveTo(11 + Math.cos(a) * 5.8, 11 + Math.sin(a) * 5.8)
                                ctx.lineTo(11 + Math.cos(a) * 8.5, 11 + Math.sin(a) * 8.5)
                                ctx.stroke()
                            }
                        }
                    }

                    MouseArea {
                        id: gearHit
                        anchors.fill: parent
                        onClicked: Shell.openPage("settings")
                    }
                }
            }
        }

        // Dynamic Loader for active page (unloads previous page to save RAM)
        Loader {
            id: pageLoader
            anchors.left: dock.right
            anchors.right: parent.right
            anchors.top: topBar.bottom
            anchors.bottom: parent.bottom
            source: root.pageSourceFor(Shell.activePage)
        }

        // Sleek CarPlay-style Floating Notification Pill
        Rectangle {
            id: toastBanner
            opacity: Shell.notifVisible ? 1.0 : 0.0
            visible: opacity > 0.01
            y: Shell.notifVisible ? (topBar.height + 12) : (topBar.height - 16)
            anchors.horizontalCenter: pageLoader.horizontalCenter
            width: Math.min(500, Math.max(240, toastRow.width + 32))
            height: 54
            radius: 27
            color: "#f2141e2b"
            border.width: 1
            border.color: "#2a3c50"
            z: 20

            Behavior on opacity { NumberAnimation { duration: 180 } }
            Behavior on y { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }

            Row {
                id: toastRow
                anchors.centerIn: parent
                spacing: 12

                Rectangle {
                    width: 30
                    height: 30
                    radius: 15
                    anchors.verticalCenter: parent.verticalCenter
                    color: Shell.notifType === "ok"
                               ? "#2fb370"
                               : (Shell.notifType === "warn" ? "#f0c475" : "#2d9cdb")

                    Text {
                        anchors.centerIn: parent
                        text: Shell.notifType === "ok" ? "✓" : (Shell.notifType === "warn" ? "!" : "i")
                        color: Shell.notifType === "warn" ? "#0b1017" : "#ffffff"
                        font.family: root.face
                        font.pixelSize: 14
                        font.bold: true
                    }
                }

                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 1

                    Text {
                        text: Shell.notifTitle
                        color: root.ink
                        font.family: root.face
                        font.pixelSize: 13
                        font.bold: true
                    }
                    Text {
                        text: Shell.notifBody
                        color: root.mutedInk
                        font.family: root.face
                        font.pixelSize: 11
                        visible: text.length > 0
                    }
                }
            }

            MouseArea {
                anchors.fill: parent
                onClicked: Shell.dismissNotification()
            }
        }

        // Shared Modal Dialog Overlay
        Rectangle {
            visible: Shell.dialogVisible
            anchors.fill: parent
            color: "#9906090e"
            z: 30

            MouseArea {
                anchors.fill: parent
            }

            Rectangle {
                anchors.centerIn: parent
                width: 440
                height: dlgCol.height + 44
                radius: 18
                color: "#111a25"
                border.width: 1
                border.color: "#2d9cdb"

                Column {
                    id: dlgCol
                    anchors.centerIn: parent
                    width: parent.width - 44
                    spacing: 12

                    Text {
                        width: parent.width
                        text: Shell.dialogTitle
                        color: root.ink
                        font.family: root.face
                        font.pixelSize: 18
                        font.bold: true
                        wrapMode: Text.WordWrap
                    }

                    Text {
                        width: parent.width
                        text: Shell.dialogBody
                        color: root.mutedInk
                        font.family: root.face
                        font.pixelSize: 13
                        wrapMode: Text.WordWrap
                    }

                    Row {
                        anchors.right: parent.right
                        spacing: 10

                        Rectangle {
                            width: 112; height: 38; radius: 10
                            color: cancelHit.pressed ? "#233040" : "#18222e"
                            border.width: 1
                            border.color: "#28394a"

                            Text {
                                anchors.centerIn: parent
                                text: Shell.dialogCancelText
                                color: root.mutedInk
                                font.family: root.face
                                font.pixelSize: 13
                                font.bold: true
                            }
                            MouseArea {
                                id: cancelHit
                                anchors.fill: parent
                                onClicked: Shell.dismissDialog(false)
                            }
                        }

                        Rectangle {
                            width: 112; height: 38; radius: 10
                            color: okHit.pressed ? "#2378ab" : "#2d9cdb"

                            Text {
                                anchors.centerIn: parent
                                text: Shell.dialogConfirmText
                                color: "#ffffff"
                                font.family: root.face
                                font.pixelSize: 13
                                font.bold: true
                            }
                            MouseArea {
                                id: okHit
                                anchors.fill: parent
                                onClicked: Shell.dismissDialog(true)
                            }
                        }
                    }
                }
            }
        }
    }
}
