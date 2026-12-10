// Copyright (C) 2025 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
// Headset panel "View" (Claude Generated 2026): molecule size, reset of its orientation, and
// "Recenter", which lays the panels and the molecule out again around the current head pose, and the
// input mode, controllers or tracked hands (Claude Generated 2026; the desktop View ▸ VR Input menu
// follows it). Comfort (Claude Generated 2026, UX test 2026-10): walking speed and text size, both
// remembered by the desktop (Settings::vrWalkSpeedLevel / vrTextSizeLevel), and the language of
// all panels (Settings::vrLanguage, Claude Generated 2026). Otherwise pure view state.
import QtQuick
import "VrStyle.js" as Style

VrPanel {
    id: panel

    required property real moleculeSize
    required property bool handInput
    /// Index into Style.walkSpeeds / Style.textScales
    required property int walkSpeedLevel
    required property int textSizeLevel
    /// Languages with a translation ({code, name}, VrSession.languages) and the one in use; a choice
    /// sends languageChosen(code). Claude Generated 2026.
    required property var languages
    required property string language
    signal languageChosen(string code)
    signal walkSpeedChosen(int level)
    signal textSizeChosen(int level)
    signal sizeDown()
    signal sizeUp()
    signal resetRotation()
    signal recenter()
    /// "Controllers" (false) or "Hands" (true) was pressed.
    signal inputChosen(bool hands)

    //% "View"
    title: qsTrId("vr.menu.view")
    width: 330

    VrStepper {
        //% "Size"
        label: qsTrId("vr.view.size")
        value: panel.moleculeSize.toFixed(0) + " cm"
        onDecrease: panel.sizeDown()
        onIncrease: panel.sizeUp()
    }

    Row {
        id: viewRow
        spacing: Style.spacing
        readonly property real buttonWidth: (parent.width - spacing) / 2
        VrButton {
            width: viewRow.buttonWidth
            //% "Reset"
            text: qsTrId("vr.view.reset")
            onClicked: panel.resetRotation()
        }
        VrButton {
            width: viewRow.buttonWidth
            //% "Recenter"
            text: qsTrId("vr.view.recenter")
            onClicked: panel.recenter()
        }
    }

    // Choices of three: walking speed (controllers' left stick) and text size of all panels.
    // Label on the left, the choices on the right, one row each (keeps the panel low).
    component Choice: Row {
        id: choice
        property string label
        property var names: []
        property int current: 0
        signal chosen(int index)
        width: parent ? parent.width : 268
        spacing: Style.spacing
        Text {
            id: choiceLabel
            width: 62
            height: 40
            verticalAlignment: Text.AlignVCenter
            text: choice.label
            color: Style.textDim
            font.pixelSize: Style.fontSmall
            wrapMode: Text.Wrap
        }
        Row {
            id: choiceRow
            spacing: 4
            readonly property real buttonWidth: (choice.width - choiceLabel.width - choice.spacing
                                                 - (choice.names.length - 1) * spacing) / Math.max(1, choice.names.length)
            Repeater {
                model: choice.names
                delegate: VrButton {
                    required property int index
                    required property string modelData
                    width: choiceRow.buttonWidth
                    height: 40
                    leftPadding: 2
                    rightPadding: 2
                    font.pixelSize: Style.fontSmall + 1
                    text: modelData
                    tone: "ghost"
                    highlighted: index === choice.current
                    onClicked: choice.chosen(index)
                }
            }
        }
    }

    Choice {
        visible: !panel.handInput   // hands walk in the room
        //% "Speed"
        label: qsTrId("vr.view.speed")
        names: [
            //% "Slow"
            qsTrId("vr.view.speedSlow"),
            //% "Normal"
            qsTrId("vr.view.speedNormal"),
            //% "Fast"
            qsTrId("vr.view.speedFast") ]
        current: panel.walkSpeedLevel
        onChosen: (index) => panel.walkSpeedChosen(index)
    }
    Choice {
        //% "Text size"
        label: qsTrId("vr.view.textSize")
        names: [
            //% "Normal"
            qsTrId("vr.view.textNormal"),
            //% "Large"
            qsTrId("vr.view.textLarge"),
            //: extra large text
            //% "XL"
            qsTrId("vr.view.textExtraLarge") ]
        current: panel.textSizeLevel
        onChosen: (index) => panel.textSizeChosen(index)
    }
    Choice {
        visible: panel.languages.length > 1
        //% "Language"
        label: qsTrId("vr.view.language")
        names: panel.languages.map(entry => entry.name)
        current: Math.max(0, panel.languages.findIndex(entry => entry.code === panel.language))
        onChosen: (index) => panel.languageChosen(panel.languages[index].code)
    }

    // Each mode clicks with its own gesture, so either button is reachable from the other mode.
    Row {
        id: inputRow
        spacing: Style.spacing
        readonly property real buttonWidth: (parent.width - spacing) / 2
        VrButton {
            width: inputRow.buttonWidth
            //% "Controllers"
            text: qsTrId("vr.view.controllers")
            tone: "ghost"
            highlighted: !panel.handInput
            onClicked: panel.inputChosen(false)
        }
        VrButton {
            width: inputRow.buttonWidth
            //% "Hands"
            text: qsTrId("vr.view.hands")
            tone: "ghost"
            highlighted: panel.handInput
            onClicked: panel.inputChosen(true)
        }
    }
}
