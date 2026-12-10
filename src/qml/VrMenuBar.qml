// Copyright (C) 2025 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
// See-through menu bar of the headset scene (Claude Generated 2026): one toggle per panel plus Help and
// the guided Tutorial (VrPanelTutorial.qml, Claude Generated 2026).
// Order as the panels stand, left to right: Simulation, Structure, View.
// It stays visible when the panels are hidden, so the way back is always in sight. A lit button means
// the panel is shown. B / Y on either controller hides or shows all panels at once (viewerxr.qml).
//   vrScene: VrScene (structureVisible, simulationVisible, viewVisible, helpVisible, tutorialVisible,
//            resumeTutorial(): reopens at the current step)
import QtQuick
import "VrStyle.js" as Style

Rectangle {
    id: bar

    required property var vrScene

    readonly property real buttonWidth: 104

    width: row.implicitWidth + 2 * Style.spacing
    height: Style.buttonHeight + 2 * Style.spacing
    radius: Style.radius
    color: Style.barColor
    border.color: Style.barBorder
    border.width: 2

    Row {
        id: row
        x: Style.spacing
        y: Style.spacing
        spacing: Style.spacing

        VrButton {
            width: bar.buttonWidth
            //% "Simulation"
            text: qsTrId("vr.menu.simulation")
            tone: "ghost"
            highlighted: bar.vrScene.simulationVisible
            onClicked: bar.vrScene.simulationVisible = !bar.vrScene.simulationVisible
        }
        VrButton {
            width: bar.buttonWidth
            //% "Structure"
            text: qsTrId("vr.menu.structure")
            tone: "ghost"
            highlighted: bar.vrScene.structureVisible
            onClicked: bar.vrScene.structureVisible = !bar.vrScene.structureVisible
        }
        VrButton {
            width: bar.buttonWidth
            //% "View"
            text: qsTrId("vr.menu.view")
            tone: "ghost"
            highlighted: bar.vrScene.viewVisible
            onClicked: bar.vrScene.viewVisible = !bar.vrScene.viewVisible
        }
        Rectangle {
            width: 2
            height: Style.buttonHeight
            color: Style.barBorder
        }
        VrButton {
            width: bar.buttonWidth
            //% "Help"
            text: "?  " + qsTrId("vr.menu.help")
            tone: "ghost"
            highlighted: bar.vrScene.helpVisible
            onClicked: bar.vrScene.helpVisible = !bar.vrScene.helpVisible
        }
        VrButton {
            width: bar.buttonWidth
            //% "Tutorial"
            text: qsTrId("vr.menu.tutorial")
            tone: "ghost"
            highlighted: bar.vrScene.tutorialVisible
            onClicked: {
                if (bar.vrScene.tutorialVisible)
                    bar.vrScene.tutorialVisible = false
                else
                    bar.vrScene.resumeTutorial()
            }
        }
    }
}
