import QtQuick 2.4

Item {
    id: netPage
    anchors.fill: parent

    property color ink: "#edf4f3"
    property color mutedInk: "#8a9ba8"
    property color mint: "#b5e3d4"
    property color amber: "#f0c475"
    property color rose: "#e58b8b"
    property color glass: "#121b26"
    property color glassHover: "#1b2938"
    property string face: "Tahoma"

    property string selectedBssid: ""
    property string selectedName: ""
    property bool symbols: false
    property bool shift: false
    property bool showPassword: false

    function backspacePassword() {
        var cursor = password.cursorPosition
        if (cursor <= 0)
            return

        var text = password.text
        var start = cursor - 1
        var unit = text.charCodeAt(start)
        var previous = text.charCodeAt(start - 1)
        if (unit >= 0xdc00 && unit <= 0xdfff
            && previous >= 0xd800 && previous <= 0xdbff)
            start--

        password.text = text.slice(0, start) + text.slice(cursor)
        password.cursorPosition = start
    }

    function closePassword() {
        password.text = ""
        netPage.showPassword = false
        keyHint.text = "Ingresa la contraseña de esta red."
        passwordPanel.visible = false
    }

    Item {
        anchors.fill: parent
        anchors.margins: 16

        // Header row
        Item {
            id: headerRow
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: 36

            Row {
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                spacing: 10

                Text {
                    text: "Red"
                    color: netPage.ink
                    font.family: netPage.face
                    font.pixelSize: 22
                    font.bold: true
                    anchors.verticalCenter: parent.verticalCenter
                }

                Rectangle {
                    visible: (Net.interfaceName.length > 0 || Shell.usbNetIface.length > 0)
                    height: 24
                    width: ifaceLabel.implicitWidth + 16
                    radius: 12
                    color: "#172330"
                    anchors.verticalCenter: parent.verticalCenter
                    Text {
                        id: ifaceLabel
                        anchors.centerIn: parent
                        text: Net.interfaceName.length > 0 ? Net.interfaceName : Shell.usbNetIface
                        color: netPage.mutedInk
                        font.family: netPage.face
                        font.pixelSize: 12
                    }
                }

                Rectangle {
                    width: 84; height: 28; radius: 9
                    anchors.verticalCenter: parent.verticalCenter
                    opacity: (Net.busy || !Net.adapterPresent || Net.hardBlocked) ? 0.45 : 1.0
                    color: scanHit.pressed ? "#233648" : "#182432"
                    border.width: 1
                    border.color: "#2d9cdb"
                    Text {
                        anchors.centerIn: parent
                        text: Net.busy ? "Buscando" : "Escanear"
                        color: netPage.mint
                        font.family: netPage.face
                        font.pixelSize: 11
                        font.bold: true
                    }
                    MouseArea {
                        id: scanHit
                        anchors.fill: parent
                        enabled: !Net.busy && Net.adapterPresent && !Net.hardBlocked
                        onClicked: Net.wifiOff ? Net.enableWifi() : Net.scan()
                    }
                }

                Rectangle {
                    width: 78; height: 28; radius: 9
                    anchors.verticalCenter: parent.verticalCenter
                    opacity: (Net.busy || !Net.adapterPresent || Net.hardBlocked) ? 0.45 : 1.0
                    color: Net.wifiOff ? "#2c1b1e" : "#153229"
                    border.width: 1
                    border.color: Net.wifiOff ? "#8a3c46" : "#2fb370"
                    Text {
                        anchors.centerIn: parent
                        text: Net.wifiOff ? "Encender" : "Apagar"
                        color: netPage.ink
                        font.family: netPage.face
                        font.pixelSize: 11
                        font.bold: true
                    }
                    MouseArea {
                        anchors.fill: parent
                        enabled: !Net.busy && Net.adapterPresent && !Net.hardBlocked
                        onClicked: Net.wifiOff ? Net.enableWifi() : Net.disableWifi()
                    }
                }
            }

            Text {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                width: 240
                horizontalAlignment: Text.AlignRight
                elide: Text.ElideRight
                text: Net.status
                textFormat: Text.PlainText
                color: Net.busy ? netPage.mint : netPage.mutedInk
                font.family: netPage.face
                font.pixelSize: 12
            }
        }

        // Left: borderless network list
        Rectangle {
            id: listPanel
            anchors.left: parent.left
            anchors.top: headerRow.bottom
            anchors.bottom: parent.bottom
            anchors.topMargin: 10
            width: 410
            radius: 16
            color: netPage.glass
            clip: true

            Text {
                anchors.centerIn: parent
                width: parent.width - 36
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                visible: networkList.count === 0
                text: Net.busy ? Net.status
                     : (!Net.adapterPresent ? "Esperando adaptador USB Wi-Fi…"
                     : (Net.hardBlocked ? "Wi-Fi bloqueado por hardware"
                     : (Net.wifiOff ? "Wi-Fi apagado. Toca Encender o Escanear"
                                    : "Toca Escanear para buscar redes")))
                color: netPage.mutedInk
                font.family: netPage.face
                font.pixelSize: 14
            }

            ListView {
                id: networkList
                anchors.fill: parent
                anchors.topMargin: 6
                anchors.bottomMargin: 6
                model: Net.networks
                boundsBehavior: Flickable.StopAtBounds
                delegate: Rectangle {
                    id: apRow
                    width: networkList.width
                    height: 54
                    property var accessPoint: modelData
                    property bool isCurrent: Net.connectedSsid.length > 0 && apRow.accessPoint.name === Net.connectedSsid
                    color: accessHit.pressed ? netPage.glassHover : (isCurrent ? "#162d32" : "transparent")

                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.leftMargin: 16
                        anchors.rightMargin: 16
                        height: 1
                        color: "#1b2836"
                        visible: index < networkList.count - 1
                    }

                    Row {
                        id: signalBars
                        anchors.left: parent.left
                        anchors.leftMargin: 16
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 3
                        height: 16
                        Repeater {
                            model: 4
                            Rectangle {
                                anchors.bottom: parent.bottom
                                width: 3
                                radius: 1
                                height: 5 + index * 3.5
                                color: apRow.accessPoint.signal >= [-90, -80, -68, -58][index]
                                     ? netPage.mint : "#283948"
                            }
                        }
                    }

                    Text {
                        anchors.left: signalBars.right
                        anchors.leftMargin: 12
                        anchors.right: kind.left
                        anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        elide: Text.ElideRight
                        text: apRow.accessPoint.name
                        textFormat: Text.PlainText
                        color: apRow.isCurrent ? netPage.mint : netPage.ink
                        font.family: netPage.face
                        font.pixelSize: 15
                        font.bold: apRow.isCurrent
                    }

                    Text {
                        id: kind
                        anchors.right: parent.right
                        anchors.rightMargin: 16
                        anchors.verticalCenter: parent.verticalCenter
                        text: apRow.isCurrent ? "Conectado"
                            : (apRow.accessPoint.security ? apRow.accessPoint.security
                            : (!apRow.accessPoint.supported ? "No compatible"
                            : (apRow.accessPoint.secured ? "WPA2" : "Abierta")))
                        color: apRow.isCurrent ? netPage.mint : netPage.mutedInk
                        font.family: netPage.face
                        font.pixelSize: 12
                        font.bold: apRow.isCurrent
                    }

                    MouseArea {
                        id: accessHit
                        anchors.fill: parent
                        enabled: apRow.accessPoint.supported && !Net.busy
                        onClicked: {
                            netPage.selectedBssid = apRow.accessPoint.bssid
                            netPage.selectedName = apRow.accessPoint.name
                            if (apRow.accessPoint.secured) {
                                password.text = ""
                                netPage.shift = false
                                netPage.symbols = false
                                netPage.showPassword = false
                                keyHint.text = "Ingresa la contraseña de esta red."
                                passwordPanel.visible = true
                                password.forceActiveFocus()
                            } else {
                                Net.connectNetwork(netPage.selectedBssid, "")
                            }
                        }
                    }
                }
            }
        }

        // Right: unified connection card (Wi-Fi + USB RNDIS + BT PAN)
        Rectangle {
            anchors.left: listPanel.right
            anchors.right: parent.right
            anchors.top: listPanel.top
            anchors.bottom: listPanel.bottom
            anchors.leftMargin: 12
            radius: 16
            color: netPage.glass

            Column {
                anchors.fill: parent
                anchors.margins: 14
                spacing: 10

                Row {
                    spacing: 8
                    Rectangle {
                        width: 9; height: 9; radius: 5
                        anchors.verticalCenter: parent.verticalCenter
                        color: (!Net.adapterPresent || Net.hardBlocked) ? netPage.rose
                             : (Net.wifiOff ? netPage.amber
                             : (Net.connectedSsid.length > 0 ? netPage.mint : netPage.mutedInk))
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: !Net.adapterPresent ? "Wi-Fi: sin adaptador"
                            : (Net.hardBlocked ? "Wi-Fi: bloqueado"
                            : (Net.wifiOff ? "Wi-Fi apagado"
                            : (Net.connectedSsid.length > 0 ? "Wi-Fi conectado" : "Wi-Fi listo")))
                        color: netPage.mutedInk
                        font.family: netPage.face
                        font.pixelSize: 12
                    }
                }

                Text {
                    width: parent.width
                    text: Net.connectedSsid || "Desconectado"
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    color: Net.connectedSsid ? netPage.mint : netPage.ink
                    font.family: netPage.face
                    font.pixelSize: 20
                    font.bold: true
                }

                Rectangle {
                    width: parent.width
                    height: 48
                    radius: 11
                    color: "#0e151f"

                    Column {
                        anchors.fill: parent
                        anchors.margins: 8
                        spacing: 2
                        Text {
                            text: "Dirección IP"
                            color: netPage.mutedInk
                            font.family: netPage.face
                            font.pixelSize: 10
                        }
                        Text {
                            width: parent.width
                            elide: Text.ElideRight
                            text: Net.address || "—"
                            color: netPage.ink
                            font.family: netPage.face
                            font.pixelSize: 14
                            font.bold: Net.address.length > 0
                        }
                    }
                }

                Rectangle {
                    width: parent.width
                    height: 36
                    radius: 10
                    visible: Net.connectedSsid.length > 0 && Net.address.length === 0
                    opacity: Net.busy ? 0.5 : 1.0
                    color: renewHit.pressed ? "#8fc7b5" : netPage.mint
                    Text {
                        anchors.centerIn: parent
                        text: "Renovar IP"
                        color: "#0b1017"
                        font.family: netPage.face
                        font.pixelSize: 13
                        font.bold: true
                    }
                    MouseArea {
                        id: renewHit
                        anchors.fill: parent
                        enabled: !Net.busy
                        onClicked: Net.renewIp()
                    }
                }

                Rectangle {
                    width: parent.width
                    height: 36
                    radius: 10
                    visible: Net.connectedSsid.length > 0
                    opacity: Net.busy ? 0.5 : 1.0
                    color: disconnectHit.pressed ? "#26384a" : "#1a2736"
                    Text {
                        anchors.centerIn: parent
                        text: "Desconectar"
                        color: netPage.ink
                        font.family: netPage.face
                        font.pixelSize: 13
                    }
                    MouseArea {
                        id: disconnectHit
                        anchors.fill: parent
                        enabled: !Net.busy
                        onClicked: Net.disconnectNetwork()
                    }
                }

                Rectangle {
                    width: parent.width
                    height: 1
                    color: "#1b2836"
                }

                // USB RNDIS compact row
                Rectangle {
                    width: parent.width
                    height: 50
                    radius: 11
                    color: "#0e151f"
                    border.width: 1
                    border.color: Shell.usbNetIp.length > 0 ? "#2fb370" : "#1b2836"

                    Row {
                        anchors.left: parent.left
                        anchors.leftMargin: 10
                        anchors.right: usbBtn.left
                        anchors.rightMargin: 6
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 8

                        Rectangle {
                            width: 8; height: 8; radius: 4
                            anchors.verticalCenter: parent.verticalCenter
                            color: Shell.usbNetIp.length > 0 ? "#2fb370" : (Shell.usbNetPresent ? netPage.amber : "#4b5a69")
                        }

                        Column {
                            width: parent.width - 16
                            spacing: 1
                            Text {
                                text: "USB (Android / iOS)"
                                color: netPage.ink
                                font.family: netPage.face
                                font.pixelSize: 12
                                font.bold: true
                            }
                            Text {
                                width: parent.width
                                elide: Text.ElideRight
                                text: Shell.usbNetIp.length > 0
                                          ? Shell.usbNetIp
                                          : (Shell.usbNetPresent ? (Shell.usbNetIface + " sin IP") : "Sin anclaje")
                                color: netPage.mutedInk
                                font.family: netPage.face
                                font.pixelSize: 10
                            }
                        }
                    }

                    Rectangle {
                        id: usbBtn
                        anchors.right: parent.right
                        anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        width: 68; height: 26; radius: 8
                        color: usbHit.pressed ? "#233648" : "#182432"
                        border.width: 1
                        border.color: "#2d9cdb"
                        Text {
                            anchors.centerIn: parent
                            text: "Conectar"
                            color: netPage.mint
                            font.family: netPage.face
                            font.pixelSize: 10
                            font.bold: true
                        }
                        MouseArea {
                            id: usbHit
                            anchors.fill: parent
                            onClicked: Shell.reconnectUsbNet()
                        }
                    }
                }

                // Bluetooth PAN compact row
                Rectangle {
                    width: parent.width
                    height: 44
                    radius: 11
                    color: "#0e151f"
                    border.width: 1
                    border.color: Shell.btNetIp.length > 0 ? "#2fb370" : "#1b2836"

                    Row {
                        anchors.left: parent.left
                        anchors.leftMargin: 10
                        anchors.right: parent.right
                        anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 8

                        Rectangle {
                            width: 8; height: 8; radius: 4
                            anchors.verticalCenter: parent.verticalCenter
                            color: Shell.btNetIp.length > 0 ? "#2fb370" : "#4b5a69"
                        }

                        Column {
                            width: parent.width - 16
                            spacing: 1
                            Text {
                                text: "Bluetooth (PAN)"
                                color: netPage.ink
                                font.family: netPage.face
                                font.pixelSize: 12
                                font.bold: true
                            }
                            Text {
                                width: parent.width
                                elide: Text.ElideRight
                                text: Shell.btNetIp.length > 0 ? Shell.btNetIp : "Sin anclaje BT"
                                color: netPage.mutedInk
                                font.family: netPage.face
                                font.pixelSize: 10
                            }
                        }
                    }
                }
            }
        }
    }

    // Modern Password Entry Overlay with Touch Keyboard
    Rectangle {
        id: passwordPanel
        anchors.fill: parent
        visible: false
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#0b1017" }
            GradientStop { position: 1.0; color: "#131c27" }
        }

        function submit() {
            if (!/^[ -~]{8,63}$/.test(password.text) && !/^[0-9a-fA-F]{64}$/.test(password.text)) {
                keyHint.text = "Usa 8–63 caracteres visibles o 64 hex."
                return
            }
            Net.connectNetwork(netPage.selectedBssid, password.text)
            netPage.closePassword()
        }

        MouseArea { anchors.fill: parent }

        Column {
            anchors.fill: parent
            anchors.margins: 16
            spacing: 9

            Text {
                width: parent.width
                text: netPage.selectedName
                textFormat: Text.PlainText
                elide: Text.ElideRight
                color: netPage.ink
                font.family: netPage.face
                font.pixelSize: 20
                font.bold: true
            }

            Rectangle {
                width: parent.width
                height: 44
                radius: 12
                color: netPage.glass
                border.width: password.activeFocus ? 2 : 0
                border.color: netPage.mint

                Text {
                    anchors.left: parent.left
                    anchors.leftMargin: 14
                    anchors.verticalCenter: parent.verticalCenter
                    visible: password.text.length === 0
                    text: "Contraseña Wi-Fi"
                    color: netPage.mutedInk
                    font.family: netPage.face
                    font.pixelSize: 15
                }
                TextInput {
                    id: password
                    anchors.left: parent.left
                    anchors.right: showToggle.left
                    anchors.leftMargin: 14
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    color: netPage.ink
                    font.family: netPage.face
                    font.pixelSize: 18
                    clip: true
                    maximumLength: 64
                    echoMode: netPage.showPassword ? TextInput.Normal : TextInput.Password
                    inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText
                    onAccepted: passwordPanel.submit()
                }
                Rectangle {
                    id: showToggle
                    width: 72
                    height: 32
                    radius: 9
                    anchors.right: parent.right
                    anchors.rightMargin: 6
                    anchors.verticalCenter: parent.verticalCenter
                    color: showHit.pressed ? "#26384a" : "#1a2736"
                    Text {
                        anchors.centerIn: parent
                        text: netPage.showPassword ? "Ocultar" : "Ver"
                        color: netPage.mint
                        font.family: netPage.face
                        font.pixelSize: 12
                        font.bold: true
                    }
                    MouseArea {
                        id: showHit
                        anchors.fill: parent
                        onClicked: netPage.showPassword = !netPage.showPassword
                    }
                }
            }

            Text {
                id: keyHint
                text: "Ingresa la contraseña de esta red."
                color: netPage.mutedInk
                font.family: netPage.face
                font.pixelSize: 12
            }

            Repeater {
                model: netPage.symbols ? ["\\/\"'", "!@#$%^&*()", "-_=+[]{}|", "~`<>:;,.?"]
                                       : ["1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm"]
                Row {
                    id: keyRow
                    property string letters: modelData
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 6
                    Repeater {
                        model: keyRow.letters.length
                        Rectangle {
                            id: key
                            width: 62
                            height: 40
                            radius: 9
                            color: keyHit.pressed ? "#2a3e52" : "#1a2634"
                            property string label: netPage.shift ? keyRow.letters.charAt(index).toUpperCase()
                                                                 : keyRow.letters.charAt(index)
                            Text {
                                anchors.centerIn: parent
                                text: key.label
                                color: netPage.ink
                                font.family: netPage.face
                                font.pixelSize: 17
                            }
                            MouseArea {
                                id: keyHit
                                anchors.fill: parent
                                onClicked: password.insert(password.cursorPosition, key.label)
                            }
                        }
                    }
                }
            }

            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 6
                Repeater {
                    model: [netPage.symbols ? "ABC" : "Símbolos", netPage.shift ? "Minús" : "Mayús",
                            "Espacio", "Borrar", "Cancelar", "Conectar"]
                    Rectangle {
                        width: index === 2 ? 136 : (index === 5 ? 110 : 96)
                        height: 40
                        radius: 10
                        color: index === 5 ? netPage.mint : (actionHit.pressed ? "#2a3e52" : "#1a2634")
                        Text {
                            anchors.centerIn: parent
                            text: modelData
                            color: index === 5 ? "#0b1017" : netPage.ink
                            font.family: netPage.face
                            font.pixelSize: 14
                            font.bold: index === 5
                        }
                        MouseArea {
                            id: actionHit
                            anchors.fill: parent
                            onClicked: {
                                switch (index) {
                                case 0: netPage.symbols = !netPage.symbols; break
                                case 1: netPage.shift = !netPage.shift; break
                                case 2: password.insert(password.cursorPosition, " "); break
                                case 3: netPage.backspacePassword(); break
                                case 4: netPage.closePassword(); break
                                case 5: passwordPanel.submit(); break
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
