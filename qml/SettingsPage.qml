import QtQuick 2.4

Item {
    id: settingsPage
    anchors.fill: parent

    Column {
        anchors.fill: parent
        anchors.margins: 22
        spacing: 12

        Text {
            text: "Ajustes"
            color: "#edf4f3"
            font.family: "Tahoma"
            font.pixelSize: 22
            font.bold: true
        }

        // Clean status summary card
        Rectangle {
            width: parent.width
            height: 68
            radius: 16
            color: "#111a25"
            border.width: 1
            border.color: "#1e2a38"

            Row {
                anchors.fill: parent
                anchors.margins: 18
                spacing: 36

                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 4
                    Text { text: "RED"; color: "#8a9ba8"; font.family: "Tahoma"; font.pixelSize: 10; font.bold: true }
                    Text {
                        text: Shell.usbNetIp.length > 0
                                  ? ("USB · " + Shell.usbNetIp)
                                  : (Net.connectedSsid.length > 0 ? Net.connectedSsid : "Sin conexión")
                        color: (Shell.usbNetIp.length > 0 || Net.connectedSsid.length > 0) ? "#b5e3d4" : "#edf4f3"
                        font.family: "Tahoma"
                        font.pixelSize: 15
                        font.bold: true
                    }
                }

                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 4
                    Text { text: "GPS"; color: "#8a9ba8"; font.family: "Tahoma"; font.pixelSize: 10; font.bold: true }
                    Text {
                        text: Maps.hasFix ? "Conectado" : "Buscando señal"
                        color: Maps.hasFix ? "#b5e3d4" : "#edf4f3"
                        font.family: "Tahoma"
                        font.pixelSize: 15
                        font.bold: true
                    }
                }
            }
        }

        // User-facing action cards
        Grid {
            width: parent.width
            columns: 2
            rowSpacing: 12
            columnSpacing: 14

            Repeater {
                model: [
                    { title: "Red e Internet", sub: "Wi-Fi y conexión por cable USB", act: "network" },
                    { title: "Mapas y Navegación", sub: "Vista de mapa y ubicación GPS", act: "maps" },
                    { title: "Ajustes del vehículo", sub: "Audio, pantalla y opciones de fábrica", act: "oem" },
                    { title: "Actualizaciones", sub: Shell.otaStatus, act: "ota" }
                ]

                Rectangle {
                    width: (parent.width - 14) / 2
                    height: 70
                    radius: 16
                    color: actHit.pressed ? "#1b2836" : "#101822"
                    border.width: 1
                    border.color: "#1e2a38"

                    Column {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.margins: 18
                        spacing: 4

                        Text {
                            text: modelData.title
                            color: "#edf4f3"
                            font.family: "Tahoma"
                            font.pixelSize: 15
                            font.bold: true
                        }
                        Text {
                            text: modelData.sub
                            color: "#8a9ba8"
                            font.family: "Tahoma"
                            font.pixelSize: 11
                            elide: Text.ElideRight
                            width: parent.width
                        }
                    }

                    MouseArea {
                        id: actHit
                        anchors.fill: parent
                        onClicked: {
                            if (modelData.act === "network")
                                Shell.openPage("network")
                            else if (modelData.act === "maps")
                                Shell.openPage("maps")
                            else if (modelData.act === "oem")
                                Shell.launchExternalApp("com.lge.bavn.settings")
                            else if (modelData.act === "ota")
                                Shell.checkUpdates()
                        }
                    }
                }
            }
        }

        Rectangle {
            visible: Shell.otaUpdates.length > 0
            width: parent.width
            height: 62
            radius: 14
            color: "#111a25"
            border.width: 1
            border.color: "#2b3b4e"

            Row {
                anchors.fill: parent
                anchors.margins: 12
                spacing: 10

                Repeater {
                    model: Shell.otaUpdates
                    Rectangle {
                        height: 36
                        width: otaBtnTxt.implicitWidth + 24
                        radius: 10
                        anchors.verticalCenter: parent.verticalCenter
                        color: otaBtnHit.pressed ? "#276491" : "#1d4f73"
                        Text {
                            id: otaBtnTxt
                            anchors.centerIn: parent
                            text: "Instalar " + modelData.title + " v" + modelData.latestVersion
                            color: "#edf4f3"
                            font.family: "Tahoma"
                            font.pixelSize: 12
                            font.bold: true
                        }
                        MouseArea {
                            id: otaBtnHit
                            anchors.fill: parent
                            enabled: !Shell.otaBusy
                            onClicked: Shell.installUpdate(modelData.appId)
                        }
                    }
                }
            }
        }
    }
}
