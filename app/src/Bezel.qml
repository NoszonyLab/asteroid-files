import QtQuick

// The bezel in whole detents
WheelHandler {
    id: bezel

    property real angle: 0
    property real last: 0

    // Clockwise is positive; pace says how fast it is turned, 1 for one detent after the other.
    signal turned(int steps, int pace)

    target: null
    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
    onWheel: (event) => {
        const now = Date.now()
        const quick = now - last < 45
        last = now
        angle -= event.angleDelta.y
        const steps = angle / 120 | 0
        angle -= steps * 120
        if (steps !== 0)
            turned(steps, quick ? 4 : 1)
    }
}
