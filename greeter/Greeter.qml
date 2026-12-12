// SPDX-FileCopyrightText: 2026 DayDve <daydve@smbit.pro>
// SPDX-License-Identifier: GPL-2.0-or-later

import QtQuick
import QtQuick.Window

import org.kde.kirigami as Kirigami
import org.kde.plasma.private.mobileshell.dpmsplugin as DPMS

import "file:///usr/share/plasma/shells/org.kde.plasma.mobileshell/contents/lockscreen" as LockScreen

/**
 * The PIN pad of the lock screen as the login screen: one user, one session, nothing to choose.
 */
Window {
    id: root

    visible: true
    visibility: Window.FullScreen
    color: "black"

    // seconds without input before the screen goes off: nothing else does that before the login
    readonly property int screenTimeout: 30
    property bool screenOn: true

    // What the lock screen's components expect of LockScreenState
    QtObject {
        id: state

        property string password: ""
        property bool waitingForAuth: greetd.busy || started
        property bool started: false
        property bool isKeyboardMode: false
        property string pinLabel: enterPinLabel
        readonly property string enterPinLabel: i18n("Enter PIN")
        readonly property string wrongPinLabel: i18n("Wrong PIN")

        function tryPassword(): void {
            if (password !== "" && !waitingForAuth) {
                greetd.login(password);
            }
        }

        function resetPassword(): void {
            password = "";
        }

        function resetPinLabel(): void {
            pinLabel = enterPinLabel;
        }
    }

    Connections {
        target: greetd

        function onWrongPassword(): void {
            state.resetPassword();
            state.pinLabel = state.wrongPinLabel;
            idle.restart();
        }

        function onFailed(message: string): void {
            state.resetPassword();
            state.pinLabel = message;
            idle.restart();
        }

        function onSessionStarted(): void {
            state.started = true;
        }
    }

    DPMS.DPMSUtil {
        id: dpms

        onDpmsTurnedOff: {
            root.screenOn = false;
            state.resetPassword();
            state.resetPinLabel();
        }
        onDpmsTurnedOn: {
            root.screenOn = true;
            idle.restart();
        }
    }

    Timer {
        id: idle
        interval: root.screenTimeout * 1000
        running: true
        onTriggered: {
            if (greetd.busy) {
                restart();
            } else {
                dpms.turnDpmsOff();
            }
        }
    }

    Connections {
        target: state

        function onPasswordChanged(): void {
            idle.restart();
        }

        function onIsKeyboardModeChanged(): void {
            idle.restart();
        }
    }

    Image {
        id: image
        anchors.fill: parent
        source: wallpaperImage
        sourceSize.height: Math.round(root.height / 4)
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        visible: false
    }

    LockScreen.WallpaperBlur {
        anchors.fill: parent
        source: image
    }

    Rectangle {
        anchors.fill: parent
        color: Qt.rgba(0, 0, 0, 0.5)
    }

    Item {
        id: content
        anchors.fill: parent
        focus: true

        Component.onCompleted: forceActiveFocus()

        Keys.onPressed: (event) => {
            if (event.key === Qt.Key_PowerOff || event.key === Qt.Key_PowerDown) {
                event.accepted = true;
                if (root.screenOn && !event.isAutoRepeat) {
                    dpms.turnDpmsOff();
                }
                return;
            }
            // a hardware keyboard
            if (event.text.length > 0) {
                state.isKeyboardMode = true;
                keypad.passwordBar.textField.forceActiveFocus();
                keypad.passwordBar.keyPress(event.text);
                event.accepted = true;
            }
        }

        // any touch keeps the screen on
        TapHandler {
            onPressedChanged: idle.restart()
        }

        LockScreen.Clock {
            id: clock
            visible: root.height > Kirigami.Units.gridUnit * 40
            layoutAlignment: Qt.AlignHCenter
            anchors {
                top: parent.top
                topMargin: Kirigami.Units.gridUnit * 3.5
                left: parent.left
                right: parent.right
            }
        }

        LockScreen.Keypad {
            id: keypad
            anchors {
                top: clock.visible ? clock.bottom : parent.top
                left: parent.left
                right: parent.right
                bottom: parent.bottom
            }
            openProgress: 1
            lockScreenState: state
        }
    }
}
