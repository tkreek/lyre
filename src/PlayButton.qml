import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// Play or pause, filled in the accent, with a ring while the stream buffers.
RoundButton {
    id: button
    property int iconSize: 22

    focusPolicy: Qt.NoFocus
    background: Rectangle {
        radius: width / 2
        color: theme.accent
        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            color: theme.accentForeground
            opacity: button.down ? 0.18 : button.hovered ? 0.08 : 0
        }
    }
    icon.source: player.playing ? "qrc:/icons/pause.svg" : "qrc:/icons/play.svg"
    icon.color: theme.accentForeground
    icon.width: iconSize
    icon.height: iconSize
    onClicked: player.playPause()

    BusyIndicator {
        anchors.fill: parent
        anchors.margins: -4
        running: player.buffering && player.playing
        visible: running
        Material.accent: theme.foreground
    }
}
