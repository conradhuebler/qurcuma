// Copyright (C) 2025 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
// Headset panel "How to use" (Claude Generated 2026): a short cheat sheet for first-time VR users, for
// controllers or tracked hands (handInput). Opens at session start and from "Help" in the menu bar;
// Close or Help hides it again. "Start tutorial" opens the guided tour (VrPanelTutorial.qml) in its
// place. Keep it in sync with viewerxr.qml (controllers), VrHandInput.qml and VrPanelTutorial.qml.
pragma ComponentBehavior: Bound
import QtQuick
import "VrStyle.js" as Style

VrPanel {
    id: panel

    required property bool handInput
    signal closeRequested()
    signal tutorialRequested()

    readonly property var actions: handInput ? handActions : controllerActions
    // One line per action (UX test 2026-10: short, readable; the tutorial explains in more detail).
    readonly property var handActions: [
        {
            keys:
                //% "Pinch"
                qsTrId("vr.help.hands.key.pinch"),
            text:
                //% "on a button presses it"
                qsTrId("vr.help.hands.pinchButton") },
        {
            keys:
                //% "Pinch molecule"
                qsTrId("vr.help.hands.key.pinchMolecule"),
            text:
                //% "hold: it moves and turns with your hand"
                qsTrId("vr.help.hands.pinchMolecule") },
        {
            keys:
                //% "Both hands"
                qsTrId("vr.help.hands.key.bothHands"),
            text:
                //% "pinch it, pull apart / together: resize"
                qsTrId("vr.help.hands.bothHands") },
        {
            keys:
                //% "Pinch atom (MD)"
                qsTrId("vr.help.hands.key.pinchAtom"),
            text:
                //% "while a simulation runs: pull it"
                qsTrId("vr.help.hands.pinchAtom") },
        {
            keys:
                //% "Quick pinch"
                qsTrId("vr.help.hands.key.quickPinch"),
            text:
                //% "on an atom selects it"
                qsTrId("vr.help.hands.quickPinch") },
        {
            keys:
                //% "Pinch handle"
                qsTrId("vr.help.hands.key.pinchHandle"),
            text:
                //% "the bar below a panel: move the panel"
                qsTrId("vr.help.hands.pinchHandle") },
        {
            keys:
                "B / Y",
            text:
                //% "on a controller: back to controllers"
                qsTrId("vr.help.hands.backToControllers") }
    ]
    readonly property var controllerActions: [
        {
            keys:
                //% "Point + Trigger"
                qsTrId("vr.help.controllers.key.pointTrigger"),
            text:
                //% "on a button presses it"
                qsTrId("vr.help.controllers.pressButton") },
        {
            keys:
                //% "Trigger on molecule"
                qsTrId("vr.help.controllers.key.triggerMolecule"),
            text:
                //% "hold: move it (no simulation)"
                qsTrId("vr.help.controllers.moveMolecule") },
        {
            keys:
                //% "Hold Grip"
                qsTrId("vr.help.controllers.key.holdGrip"),
            text:
                //% "turn your hand: the molecule turns"
                qsTrId("vr.help.controllers.turnMolecule") },
        {
            keys:
                //% "Right stick ↕"
                qsTrId("vr.help.controllers.key.rightStickUpDown"),
            text:
                //% "molecule larger / smaller"
                qsTrId("vr.help.controllers.zoom") },
        {
            keys:
                //% "Both Grips"
                qsTrId("vr.help.controllers.key.bothGrips"),
            text:
                //% "pull apart / together: resize"
                qsTrId("vr.help.controllers.resize") },
        {
            keys:
                "A / X",
            text:
                //% "selects the atom under the ray"
                qsTrId("vr.help.controllers.select") },
        {
            keys:
                //% "Trigger on atom"
                qsTrId("vr.help.controllers.key.triggerAtom"),
            text:
                //% "while a simulation runs: pull it"
                qsTrId("vr.help.controllers.pullAtom") },
        {
            keys:
                //% "Trigger on handle"
                qsTrId("vr.help.controllers.key.triggerHandle"),
            text:
                //% "the bar below a panel: move it"
                qsTrId("vr.help.controllers.movePanel") },
        {
            keys:
                "B / Y",
            text:
                //% "hides / shows all panels"
                qsTrId("vr.help.controllers.hidePanels") },
        {
            keys:
                //% "Left stick"
                qsTrId("vr.help.controllers.key.leftStick"),
            text:
                //: %1 is the View panel's name
                //% "walk where you look (speed: %1)"
                qsTrId("vr.help.controllers.walk").arg(qsTrId("vr.menu.view")) },
        {
            keys:
                //% "Right stick ↔"
                qsTrId("vr.help.controllers.key.rightStickLeftRight"),
            text:
                //% "turn yourself by 45°"
                qsTrId("vr.help.controllers.turnYourself") }
    ]

    //% "How to use"
    title: qsTrId("vr.help.title")
    width: 500

    // Compact (Claude Generated 2026): the panel stands beside the molecule above the menu bar, so its
    // height decides how far up the user looks. Tutorial and Close sit in the title row.
    headerItems: [
        VrButton {
            height: 40
            //% "Tutorial"
            text: "▶ " + qsTrId("vr.menu.tutorial")
            tone: "primary"
            onClicked: panel.tutorialRequested()
        },
        VrButton {
            height: 40
            //% "Close"
            text: qsTrId("vr.common.close")
            onClicked: panel.closeRequested()
        }
    ]

    Text {
        width: parent.width
        text: panel.handInput
              //% "Both hands work the same. The dot between thumb and index finger shows where a pinch lands."
              ? qsTrId("vr.help.hands.intro")
              //% "Both controllers work the same – use either hand. Only the sticks differ."
              : qsTrId("vr.help.controllers.intro")
        color: Style.textDim
        font.pixelSize: Style.fontSmall
        wrapMode: Text.Wrap
    }

    Column {
        width: parent.width
        spacing: 3
        Repeater {
            model: panel.actions
            delegate: Item {
                id: actionRow
                required property var modelData
                width: panel.width - 2 * Style.padding
                height: Math.max(30, description.implicitHeight)

                Rectangle {
                    id: keyChip
                    width: 165
                    height: 28
                    anchors.verticalCenter: parent.verticalCenter
                    radius: 6
                    color: Style.button
                    border.color: Style.buttonBorder
                    Text {
                        anchors.centerIn: parent
                        text: actionRow.modelData.keys
                        color: Style.title
                        font.pixelSize: Style.fontSmall + 1
                        font.weight: Font.DemiBold
                        width: parent.width - 8
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                    }
                }
                Text {
                    id: description
                    anchors.left: keyChip.right
                    anchors.leftMargin: Style.spacing
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    text: actionRow.modelData.text
                    color: Style.text
                    font.pixelSize: Style.fontBody
                    wrapMode: Text.Wrap
                }
            }
        }
    }
}
