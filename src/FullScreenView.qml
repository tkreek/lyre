import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Effects
import QtQuick.Layouts
import Lyre
import "Format.js" as Format

// The whole window for the music, at whatever size it is: the cover large
// beside the title, the spectrum moving along the bottom, all over a blur of
// the cover. The controls and the pointer fade away while the mouse is
// still; moving it brings them back. The keyboard works as everywhere else.
FocusScope {
    id: view
    property bool shown: false
    signal exitRequested()

    opacity: shown ? 1 : 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }

    // Still for a few seconds while music plays: only the music remains on
    // screen. Paused, the controls stay.
    property bool still: false
    readonly property bool idle: still && player.playing
    function wake() {
        still = false
        idleTimer.restart()
    }
    onShownChanged: if (shown) wake()
    Timer {
        id: idleTimer
        interval: 3000
        onTriggered: view.still = true
    }

    readonly property int nextIndex: player.currentIndex + 1 < player.queue.count ? player.currentIndex + 1 : -1
    // Side by side on a wide screen, stacked on a tall one.
    readonly property bool stacked: width < height * 1.15
    readonly property real artSize: stacked ? Math.min(width * 0.72, height * 0.44)
                                            : Math.min(height * 0.56, width * 0.36)
    // Text and controls grow and shrink with the window, around their usual
    // size in a window of about 1400 × 900.
    readonly property real k: Math.max(0.7, Math.min(2.2, Math.min(width / 1400, height / 900)))
    function px(n) { return Math.round(n * k) }

    // Keys the shortcuts don't take stay here, rather than reaching the
    // hidden list beneath (Enter would play whatever is selected there).
    Keys.onPressed: (event) => event.accepted = true

    Rectangle {
        anchors.fill: parent
        color: theme.background
    }

    // The backdrop: the cover blurred small and scaled up to fill the
    // screen, so only its colours remain, whatever the screen's size.
    Item {
        anchors.centerIn: parent
        width: 160
        height: 160
        scale: Math.max(view.width, view.height) * 1.3 / width
        CoverArt {
            id: backdrop
            anchors.fill: parent
            imageId: player.imageId
            imageTag: player.imageTag
            visible: false
        }
        MultiEffect {
            anchors.fill: backdrop
            source: backdrop
            visible: backdrop.ready
            blurEnabled: true
            blur: 1.0
            blurMax: 48
            saturation: 0.25
            opacity: 0.6
        }
    }
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0.0; color: Qt.alpha(theme.background, 0.5) }
            GradientStop { position: 0.6; color: Qt.alpha(theme.background, 0.72) }
            GradientStop { position: 1.0; color: Qt.alpha(theme.background, 0.92) }
        }
    }

    SpectrumLine {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Math.round(parent.height * (view.stacked ? 0.2 : 0.3))
        spectrum: player.spectrum
        color: theme.accent
        lineWidth: Math.max(2, view.px(theme.fontSize / 5))
    }

    GridLayout {
        id: content
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -Math.round(parent.height * (view.stacked ? 0.06 : 0.08))
        columns: view.stacked ? 1 : 2
        columnSpacing: Math.round(view.artSize * 0.14)
        rowSpacing: view.px(theme.fontSize * 2)
        visible: player.hasTrack

        CoverArt {
            Layout.preferredWidth: view.artSize
            Layout.preferredHeight: view.artSize
            Layout.alignment: Qt.AlignHCenter | Qt.AlignVCenter
            imageId: player.imageId
            imageTag: player.imageTag
            layer.enabled: true
            layer.effect: MultiEffect {
                shadowEnabled: true
                shadowColor: "black"
                shadowBlur: 1.0
                shadowOpacity: 0.55
                shadowVerticalOffset: Math.round(view.artSize * 0.03)
                autoPaddingEnabled: true
            }
        }

        ColumnLayout {
            id: details
            readonly property real textWidth: view.stacked ? Math.min(view.width * 0.82, view.px(760))
                                                           : Math.min(view.width * 0.42, view.px(760))
            Layout.preferredWidth: textWidth
            Layout.maximumWidth: textWidth
            Layout.alignment: Qt.AlignVCenter
            spacing: view.px(theme.fontSize * 0.5)
            readonly property int align: view.stacked ? Text.AlignHCenter : Text.AlignLeft

            Label {
                Layout.fillWidth: true
                horizontalAlignment: details.align
                text: qsTr("Now Playing").toUpperCase()
                color: theme.accent
                font.pixelSize: view.px(theme.fontSize - 1)
                font.weight: Font.DemiBold
                font.letterSpacing: view.px(2)
            }
            Label {
                Layout.fillWidth: true
                horizontalAlignment: details.align
                text: player.title
                wrapMode: Text.Wrap
                maximumLineCount: 3
                elide: Text.ElideRight
                lineHeight: 1.05
                font.pixelSize: view.px(theme.fontSize * (view.stacked ? 2.2 : 2.8))
                font.weight: Font.Bold
                color: theme.foreground
            }
            Label {
                Layout.fillWidth: true
                horizontalAlignment: details.align
                text: player.artist
                elide: Text.ElideRight
                font.pixelSize: view.px(theme.fontSize * 1.4)
                color: theme.foreground
                opacity: 0.88
            }
            Label {
                Layout.fillWidth: true
                horizontalAlignment: details.align
                visible: player.album.length > 0
                text: player.album
                elide: Text.ElideRight
                font.pixelSize: view.px(theme.fontSize * 1.1)
                color: theme.muted
            }

            // Where the track is, as a thin line; click or drag to move.
            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: view.px(theme.fontSize * 1.2)
                spacing: view.px(12)
                Label {
                    text: Format.time(seek.pressed ? seek.at : player.position)
                    color: theme.muted
                    font.pixelSize: view.px(theme.fontSize - 2)
                    font.features: { "tnum": 1 }
                }
                Item {
                    id: track
                    Layout.fillWidth: true
                    implicitHeight: view.px(18)
                    readonly property real fraction: player.duration > 0
                        ? Math.min(1, (seek.pressed ? seek.at : player.position) / player.duration) : 0
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width
                        height: view.px(seek.containsMouse || seek.pressed ? 5 : 3)
                        radius: height / 2
                        color: Qt.alpha(theme.foreground, 0.16)
                        Rectangle {
                            width: parent.width * track.fraction
                            height: parent.height
                            radius: parent.radius
                            color: theme.accent
                        }
                    }
                    MouseArea {
                        id: seek
                        property real at: 0
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        function place(x) { at = Math.max(0, Math.min(1, x / width)) * player.duration }
                        onPressed: (mouse) => place(mouse.x)
                        onPositionChanged: (mouse) => { if (pressed) place(mouse.x) }
                        onReleased: player.seek(at)
                    }
                }
                Label {
                    text: Format.time(player.duration)
                    color: theme.muted
                    font.pixelSize: view.px(theme.fontSize - 2)
                    font.features: { "tnum": 1 }
                }
            }

            RowLayout {
                Layout.alignment: view.stacked ? Qt.AlignHCenter : Qt.AlignLeft
                Layout.leftMargin: view.stacked ? 0 : -view.px(10)
                spacing: view.px(8)
                opacity: view.idle ? 0 : 1
                Behavior on opacity { NumberAnimation { duration: 400 } }
                IconButton {
                    iconName: "shuffle"
                    iconSize: view.px(20)
                    active: player.shuffle
                    tip: qsTr("Shuffle (S)")
                    onClicked: player.shuffle = !player.shuffle
                }
                IconButton {
                    iconName: "previous"
                    iconSize: view.px(28)
                    tip: qsTr("Previous (P)")
                    onClicked: player.previous()
                }
                PlayButton {
                    implicitWidth: view.px(theme.fontSize * 4)
                    implicitHeight: implicitWidth
                    iconSize: view.px(28)
                }
                IconButton {
                    iconName: "next"
                    iconSize: view.px(28)
                    enabled: player.canNext
                    tip: qsTr("Next (N)")
                    onClicked: player.next()
                }
                IconButton {
                    iconName: player.repeat === 2 ? "repeat-one" : "repeat"
                    iconSize: view.px(20)
                    active: player.repeat !== 0
                    tip: player.repeat === 2 ? qsTr("Repeat track (R)") : player.repeat === 1 ? qsTr("Repeat queue (R)") : qsTr("Repeat off (R)")
                    onClicked: player.cycleRepeat()
                }
            }

            Label {
                Layout.fillWidth: true
                horizontalAlignment: details.align
                visible: view.nextIndex >= 0
                text: view.nextIndex >= 0 ? qsTr("Up next: %1").arg(player.queue.get(view.nextIndex).name) : ""
                elide: Text.ElideRight
                color: theme.muted
                font.pixelSize: view.px(theme.fontSize - 1)
            }
        }
    }

    Label {
        anchors.centerIn: parent
        visible: !player.hasTrack
        text: qsTr("Nothing is playing.")
        color: theme.muted
    }

    // Behind the controls, so they still take clicks: wakes the view on any
    // movement, hides the pointer when idle, and a double click leaves.
    MouseArea {
        anchors.fill: parent
        z: -1
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton
        cursorShape: view.idle ? Qt.BlankCursor : Qt.ArrowCursor
        onPositionChanged: view.wake()
        onPressed: view.wake()
        onDoubleClicked: view.exitRequested()
    }

    IconButton {
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: 16
        iconName: "fullscreen-exit"
        tip: qsTr("Exit full screen (Esc)")
        opacity: view.idle ? 0 : 0.8
        Behavior on opacity { NumberAnimation { duration: 400 } }
        onClicked: view.exitRequested()
    }
}
