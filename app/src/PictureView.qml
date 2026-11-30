import QtQuick
import org.asteroid.controls
import org.asteroid.utils
import org.asteroid.files

// A picture that fills the circle; the bezel and two fingers make it larger and smaller, a finger moves it.
Item {
    id: view

    property alias handle: picture.handle
    property alias format: picture.format
    property alias playing: picture.playing
    property string title

    signal details()

    readonly property bool ready: picture.state === "ready"
    readonly property real fill: ready ? Math.max(width / picture.pixelWidth, height / picture.pixelHeight) : 1
    // All of it: within the circle, or the square
    readonly property real whole: {
        if (!ready)
            return 1
        if (DeviceSpecs.hasRoundScreen)
            return width / Math.hypot(picture.pixelWidth, picture.pixelHeight)
        return Math.min(width / picture.pixelWidth, height / picture.pixelHeight)
    }
    readonly property real most: Math.max(fill, 1) * 6
    property real factor: fill
    property real moveX: 0
    property real moveY: 0

    onReadyChanged: {
        factor = Qt.binding(() => view.fill)
        moveX = 0
        moveY = 0
    }

    // The edge of a picture does not come further in than the edge of the screen, or it is in the middle.
    function bound(value, length) {
        const room = Math.max(0, (length * factor - width) / 2)
        return Math.max(-room, Math.min(room, value))
    }

    function place(x, y) {
        moveX = bound(x, picture.pixelWidth)
        moveY = bound(y, picture.pixelHeight)
    }

    function zoomTo(value, x, y) {
        const next = Math.max(Math.min(whole, fill), Math.min(most, value))
        const ratio = next / factor
        const dx = x - width / 2, dy = y - height / 2
        factor = next
        place(dx - (dx - moveX) * ratio, dy - (dy - moveY) * ratio)
    }

    clip: true

    Picture {
        id: picture
        objectName: "picture"
        width: pixelWidth * view.factor
        height: pixelHeight * view.factor
        x: (view.width - width) / 2 + view.moveX
        y: (view.height - height) / 2 + view.moveY
    }

    Bezel {
        enabled: view.ready
        onTurned: (steps) => view.zoomTo(view.factor * Math.pow(1.15, steps), view.width / 2, view.height / 2)
    }

    PinchHandler {
        target: null
        enabled: view.ready
        property real before: 1
        onActiveChanged: if (active) before = view.factor
        onActiveScaleChanged: if (active) view.zoomTo(before * activeScale, centroid.position.x, centroid.position.y)
    }

    DragHandler {
        target: null
        enabled: view.ready
        property real startX: 0
        property real startY: 0
        onActiveChanged: {
            if (active) {
                startX = view.moveX
                startY = view.moveY
            }
        }
        onActiveTranslationChanged: if (active) view.place(startX + activeTranslation.x, startY + activeTranslation.y)
    }

    TapHandler {
        gesturePolicy: TapHandler.DragThreshold
        exclusiveSignals: TapHandler.SingleTap | TapHandler.DoubleTap
        onSingleTapped: caption.shown = !caption.shown
        onDoubleTapped: {
            if (view.ready)
                view.zoomTo(Math.abs(view.factor - view.fill) < 0.01 * view.fill ? view.whole : view.fill,
                            view.width / 2, view.height / 2)
        }
    }

    Words {
        anchors.centerIn: parent
        width: Dims.l(72)
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        color: Style.quiet
        visible: !view.ready
        text: picture.state === "reading" ? qsTrId("id-reading") : Style.problem(picture.state)
    }

    Rectangle {
        id: caption

        property bool shown: false

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: Dims.l(40)
        gradient: Gradient {
            GradientStop { position: 0; color: "transparent" }
            GradientStop { position: 0.35; color: "#B0000000" }
            GradientStop { position: 1; color: "#E0000000" }
        }
        visible: opacity > 0
        opacity: shown || (!view.ready && picture.state !== "reading") ? 1 : 0

        Behavior on opacity { NumberAnimation { duration: 150 } }

        Column {
            anchors.horizontalCenter: parent.horizontalCenter
            y: Dims.l(8)
            width: Dims.l(60)

            Words {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: view.title
            }

            Words {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                font.pixelSize: Dims.l(4.4)
                color: Style.quiet
                visible: picture.sourceWidth > 0
                text: {
                    const size = picture.sourceWidth + " × " + picture.sourceHeight
                    //% "%1, shown still"
                    return picture.cut ? qsTrId("id-still").arg(size) : size
                }
            }
        }

        IconButton {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: Dims.l(4)
            width: Dims.l(13)
            iconName: "ios-information-circle"
            iconColor: Style.quiet
            enabled: caption.visible
            onClicked: view.details()
        }
    }
}
