import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: root
    objectName: "errorBanner"

    signal retryClicked()
    signal dismissClicked()

    readonly property bool hasError: backend.errorMessage !== ""

    visible: hasError
    implicitHeight: hasError ? Math.max(38, contentRow.implicitHeight + 12) : 0
    color: Qt.rgba(theme.red.r, theme.red.g, theme.red.b, 0.12)

    RowLayout {
        id: contentRow
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 12
        anchors.topMargin: 5
        anchors.bottomMargin: 6
        spacing: 10

        Label {
            id: messageLabel
            objectName: "errorMessage"
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            text: backend.errorMessage
            color: theme.foreground
            font.pixelSize: Math.max(12, theme.baseTextSize)
            wrapMode: Text.Wrap
        }

        Button {
            id: retryButton
            objectName: "retryButton"
            visible: backend.hasRetry
            Layout.alignment: Qt.AlignVCenter
            implicitHeight: 28
            leftPadding: 12
            rightPadding: 12
            topPadding: 0
            bottomPadding: 0
            topInset: 0
            bottomInset: 0
            text: qsTr("Retry")
            Material.roundedScale: theme.smallRadius
            focusPolicy: Qt.NoFocus
            onClicked: root.retryClicked()

            background: Rectangle {
                radius: theme.smallRadius
                color: retryButton.down
                    ? Qt.rgba(theme.red.r, theme.red.g, theme.red.b, 0.30)
                    : retryButton.hovered
                        ? Qt.rgba(theme.red.r, theme.red.g, theme.red.b, 0.22)
                        : Qt.rgba(theme.red.r, theme.red.g, theme.red.b, 0.14)
                border.width: 1
                border.color: theme.red
            }

            contentItem: Label {
                text: retryButton.text
                font.pixelSize: Math.max(12, theme.baseTextSize)
                font.weight: Font.Medium
                color: theme.foreground
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
        }

        Button {
            id: dismissButton
            objectName: "dismissButton"
            Layout.alignment: Qt.AlignVCenter
            implicitHeight: 28
            leftPadding: 12
            rightPadding: 12
            topPadding: 0
            bottomPadding: 0
            topInset: 0
            bottomInset: 0
            text: qsTr("Dismiss")
            Material.roundedScale: theme.smallRadius
            focusPolicy: Qt.NoFocus
            onClicked: root.dismissClicked()

            background: Rectangle {
                radius: theme.smallRadius
                color: dismissButton.down
                    ? Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.14)
                    : dismissButton.hovered
                        ? Qt.rgba(theme.foreground.r, theme.foreground.g, theme.foreground.b, 0.08)
                        : "transparent"
                border.width: 1
                border.color: Qt.rgba(theme.muted.r, theme.muted.g, theme.muted.b, 0.45)
            }

            contentItem: Label {
                text: dismissButton.text
                font.pixelSize: Math.max(12, theme.baseTextSize)
                color: theme.foreground
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
        }
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        color: theme.red
    }
}
