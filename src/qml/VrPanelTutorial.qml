// Copyright (C) 2025 - 2026 Conrad Hübler <Conrad.Huebler@gmx.net>
// Headset panel "Tutorial" (Claude Generated 2026): a short guided tour of the basic controls, one step
// at a time, for controllers or tracked hands (handInput). Started from "Tutorial" in the menu bar,
// the Help panel or the desktop (View ▸ Start VR Tutorial). UX test 2026-10: "too complicated without
// an introduction", 2 of 6 asked for a tutorial.
//
// A step with an action finishes when the user does it: VrScene.reportAction(name) calls actionDone()
// (names: rotate, carry, zoom, select, walk, turn, panelsShown, panelMove; sent by viewerxr.qml and
// VrHandInput.qml). The step then shows a tick and the next one follows after
// Style.tutorialAdvanceMilliseconds. "Skip" passes a step the user cannot or will not do; a step
// without an action (welcome, end) goes on with "Next", which is itself the first exercise: point
// and click. Keep the texts in sync with viewerxr.qml, VrHandInput.qml and VrPanelHelp.qml.
pragma ComponentBehavior: Bound
import QtQuick
import "VrStyle.js" as Style

VrPanel {
    id: panel

    required property bool handInput
    /// A simulation runs: the molecule cannot be carried then (atoms are pulled instead).
    property bool simulationActive: false
    signal closeRequested()
    signal helpRequested()

    // Texts name other labels (Next, View ▸ Speed, Help) through %1 / %2, so a translation stays in
    // step with the buttons and menus it points at.
    readonly property var controllerSteps: [
        { action: "",
          //% "Welcome"
          title: qsTrId("vr.tutorial.controllers.welcome.title"),
          //: %1 is the label of the Next button
          //% "This short tour shows the basic controls. Both controllers work the same – use either hand.\n\nTry it right away: point the ray at \"%1\" below and pull the trigger (index finger)."
          text: qsTrId("vr.tutorial.controllers.welcome.text").arg(panel.nextLabel) },
        { action: "rotate",
          //% "Turn the molecule"
          title: qsTrId("vr.tutorial.controllers.rotate.title"),
          //% "Hold the grip button (middle finger) and turn your hand. The molecule turns along."
          text: qsTrId("vr.tutorial.controllers.rotate.text") },
        { action: "carry",
          //% "Move the molecule"
          title: qsTrId("vr.tutorial.controllers.carry.title"),
          //% "Point at the molecule, hold the trigger and move the controller. Let go to drop it."
          text: qsTrId("vr.tutorial.controllers.carry.text") },
        { action: "zoom",
          //% "Zoom"
          title: qsTrId("vr.tutorial.controllers.zoom.title"),
          //% "Push the right stick forward to make the molecule larger, pull it back to make it smaller.\n\nOr hold both grips and pull your hands apart or together."
          text: qsTrId("vr.tutorial.controllers.zoom.text") },
        { action: "select",
          //% "Select an atom"
          title: qsTrId("vr.tutorial.controllers.select.title"),
          //% "Point at an atom – a bright shell shows it – and press A or X. Selected atoms pulse."
          text: qsTrId("vr.tutorial.controllers.select.text") },
        { action: "walk",
          //% "Walk"
          title: qsTrId("vr.tutorial.controllers.walk.title"),
          //: %1 is the menu path View ▸ Speed
          //% "Tilt the left stick to move where you look. A slight tilt is slow.\n\nToo fast or too slow? %1 changes it."
          text: qsTrId("vr.tutorial.controllers.walk.text").arg(qsTrId("vr.menu.view") + " ▸ " + qsTrId("vr.view.speed")) },
        { action: "turn",
          //% "Turn yourself"
          title: qsTrId("vr.tutorial.controllers.turn.title"),
          //% "Push the right stick left or right to turn by 45°."
          text: qsTrId("vr.tutorial.controllers.turn.text") },
        { action: "panelsShown",
          //% "Panels"
          title: qsTrId("vr.tutorial.controllers.panels.title"),
          //% "Press B or Y to hide the panels, then once more to bring them back."
          text: qsTrId("vr.tutorial.controllers.panels.text") },
        { action: "panelMove",
          //% "Move a panel"
          title: qsTrId("vr.tutorial.controllers.panelMove.title"),
          //% "Point at the bar below a panel, hold the trigger and point elsewhere. The panel follows."
          text: qsTrId("vr.tutorial.controllers.panelMove.text") },
        { action: "",
          //% "Done!"
          title: qsTrId("vr.tutorial.controllers.done.title"),
          //: %1 is the menu path View ▸ Recenter, %2 the Help button
          //% "Lost the molecule? %1 puts everything in front of you again.\n\n\"%2\" in the menu bar lists all controls."
          text: qsTrId("vr.tutorial.controllers.done.text").arg(qsTrId("vr.menu.view") + " ▸ " + qsTrId("vr.view.recenter")).arg(qsTrId("vr.menu.help")) }
    ]
    readonly property var handSteps: [
        { action: "",
          //% "Welcome"
          title: qsTrId("vr.tutorial.hands.welcome.title"),
          //: %1 is the label of the Next button
          //% "This short tour shows the hand controls. Both hands work the same.\n\nTry it right away: touch \"%1\" below and pinch (thumb and index finger together)."
          text: qsTrId("vr.tutorial.hands.welcome.text").arg(panel.nextLabel) },
        { action: "carry",
          //% "Hold the molecule"
          title: qsTrId("vr.tutorial.hands.carry.title"),
          //% "Reach for the molecule, pinch on or near it and hold. It moves and turns with your hand."
          text: qsTrId("vr.tutorial.hands.carry.text") },
        { action: "zoom",
          //% "Resize"
          title: qsTrId("vr.tutorial.hands.zoom.title"),
          //% "Pinch the molecule with both hands, then pull them apart or together."
          text: qsTrId("vr.tutorial.hands.zoom.text") },
        { action: "select",
          //% "Select an atom"
          title: qsTrId("vr.tutorial.hands.select.title"),
          //% "Touch an atom – a bright shell shows it – and pinch quickly. Selected atoms pulse."
          text: qsTrId("vr.tutorial.hands.select.text") },
        { action: "panelMove",
          //% "Move a panel"
          title: qsTrId("vr.tutorial.hands.panelMove.title"),
          //% "Pinch the bar below a panel and move your hand. The panel follows."
          text: qsTrId("vr.tutorial.hands.panelMove.text") },
        { action: "",
          //% "Done!"
          title: qsTrId("vr.tutorial.hands.done.title"),
          //: %1 is the menu path View ▸ Recenter, %2 the Help button
          //% "Lost the molecule? %1 puts everything in front of you again.\n\n\"%2\" in the menu bar lists all controls. B or Y on a controller switches back to controllers."
          text: qsTrId("vr.tutorial.hands.done.text").arg(qsTrId("vr.menu.view") + " ▸ " + qsTrId("vr.view.recenter")).arg(qsTrId("vr.menu.help")) }
    ]
    readonly property var steps: handInput ? handSteps : controllerSteps

    property int step: 0
    /// The current step's action was done: tick shown, next step pending.
    property bool stepDone: false
    /// The last step was confirmed; reopening from the menu bar then starts over (VrScene.resumeTutorial).
    property bool finished: false
    readonly property var current: steps[Math.min(step, steps.length - 1)]
    readonly property bool lastStep: step >= steps.length - 1
    //% "Next"
    readonly property string nextLabel: qsTrId("vr.tutorial.next")
    //% "Skip"
    readonly property string skipLabel: qsTrId("vr.tutorial.skip")
    readonly property bool cannotDoNow: current.action === "carry" && simulationActive

    /// Start the tour from the first step.
    function restart() {
        advanceTimer.stop()
        stepDone = false
        finished = false
        step = 0
    }
    function next() {
        advanceTimer.stop()
        stepDone = false
        if (lastStep) {
            finished = true
            closeRequested()
        }
        else
            step++
    }
    function back() {
        advanceTimer.stop()
        stepDone = false
        if (step > 0)
            step--
    }
    /// A gesture was done (VrScene.reportAction); finishes the step if it asks for it.
    function actionDone(name) {
        if (stepDone || current.action === "" || current.action !== name)
            return
        stepDone = true
        advanceTimer.restart()
    }

    onHandInputChanged: restart()   // other steps for the other input mode

    Timer {
        id: advanceTimer
        interval: Style.tutorialAdvanceMilliseconds
        onTriggered: panel.next()
    }

    //% "Tutorial"
    title: qsTrId("vr.menu.tutorial")
    width: 460

    headerItems: [
        Text {
            height: 40
            verticalAlignment: Text.AlignVCenter
            text: (panel.step + 1) + " / " + panel.steps.length
            color: Style.textDim
            font.pixelSize: Style.fontBody
        },
        VrButton {
            height: 40
            //% "Close"
            text: qsTrId("vr.common.close")
            onClicked: panel.closeRequested()
        }
    ]

    // progress: one dot per step, done ones filled
    Row {
        spacing: 6
        Repeater {
            model: panel.steps.length
            delegate: Rectangle {
                required property int index
                width: 22
                height: 8
                radius: 4
                color: index < panel.step || (index === panel.step && panel.stepDone) ? Style.tutorialDone
                     : index === panel.step ? Style.hoverRing : Style.button
            }
        }
    }

    Text {
        width: parent.width
        text: panel.current.title
        color: Style.title
        font.pixelSize: Style.fontTitle
        font.weight: Font.DemiBold
    }

    Text {
        width: parent.width
        text: panel.current.text
        color: Style.text
        font.pixelSize: Style.fontBody + 1
        lineHeight: 1.15
        wrapMode: Text.Wrap
    }

    // what the step waits for: the tick once done
    Rectangle {
        visible: panel.current.action !== ""
        width: parent.width
        height: 40
        radius: Style.buttonRadius
        color: panel.stepDone ? Style.tutorialDone : "transparent"
        border.width: panel.stepDone ? 0 : 2
        border.color: panel.cannotDoNow ? Style.paused : Style.buttonBorder
        Text {
            anchors.centerIn: parent
            width: parent.width - 2 * Style.spacing
            horizontalAlignment: Text.AlignHCenter
            text: panel.stepDone
                //% "Well done!"
                ? "✓  " + qsTrId("vr.tutorial.wellDone")
                : panel.cannotDoNow
                //: %1 is the label of the Skip button
                //% "Not while a simulation runs – %1"
                ? qsTrId("vr.tutorial.notDuringSimulation").arg(panel.skipLabel)
                //% "Your turn – try it now"
                : qsTrId("vr.tutorial.yourTurn")
            color: panel.stepDone ? "#ffffff" : panel.cannotDoNow ? Style.paused : Style.textDim
            font.pixelSize: Style.fontBody
            font.weight: panel.stepDone ? Font.DemiBold : Font.Normal
            elide: Text.ElideRight
        }
    }

    Row {
        id: navRow
        spacing: Style.spacing
        readonly property real buttonWidth: (parent.width - 2 * spacing) / 3
        VrButton {
            width: navRow.buttonWidth
            //% "Back"
            text: "◀  " + qsTrId("vr.tutorial.back")
            enabled: panel.step > 0
            onClicked: panel.back()
        }
        VrButton {
            width: navRow.buttonWidth
            //% "Help"
            text: qsTrId("vr.menu.help")
            onClicked: panel.helpRequested()
        }
        VrButton {
            width: navRow.buttonWidth
            text: panel.lastStep
                  //% "Finish"
                  ? qsTrId("vr.tutorial.finish")
                  : (panel.current.action === "" || panel.stepDone ? panel.nextLabel : panel.skipLabel) + "  ▶"
            tone: panel.current.action === "" || panel.stepDone ? "primary" : "normal"
            onClicked: panel.next()
        }
    }
}
