import QtQuick
import org.asteroid.controls

// The bezel scrolls what it is in: the same distance for every detent, more when it is turned quickly,
// and it runs out softly.
WheelHandler {
    id: scroll

    required property Flickable flickable
    readonly property real detent: Dims.l(7.5)
    // What is still to go
    property real left: 0
    readonly property bool running: frames.running
    property real last: 0

    target: null
    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
    onWheel: (event) => {
        const turn = -event.angleDelta.y / 120
        if (turn === 0)
            return
        const now = Date.now()
        const pause = Math.max(1, now - last) * Math.abs(1 / turn)
        last = now
        flickable.cancelFlick()
        // Turned back, it does not go on first.
        if (left * turn < 0)
            left = 0
        left += turn * detent * Math.max(1, Math.min(3.5, 90 / pause))
        frames.running = true
    }

    // For a finger
    function stop() {
        left = 0
        frames.running = false
    }

    readonly property Connections finger: Connections {
        target: scroll.flickable
        function onDraggingChanged() { if (scroll.flickable.dragging) scroll.stop() }
    }

    readonly property FrameAnimation frames: FrameAnimation {
        onTriggered: {
            const part = scroll.left * (1 - Math.exp(-Math.min(frameTime, 0.05) / 0.07))
            const step = Math.abs(scroll.left) < 1 ? scroll.left : part
            const top = scroll.flickable.originY
            const end = Math.max(top, top + scroll.flickable.contentHeight - scroll.flickable.height)
            const to = Math.max(top, Math.min(end, scroll.flickable.contentY + step))
            scroll.left = to === scroll.flickable.contentY + step ? scroll.left - step : 0
            scroll.flickable.contentY = to
            if (scroll.left === 0)
                running = false
        }
    }
}
