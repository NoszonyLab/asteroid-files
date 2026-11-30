import QtQuick

// The bezel in whole detents
WheelHandler {
    id: bezel

    property real angle: 0

    // Clockwise is positive.
    signal turned(int steps)

    target: null
    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
    onWheel: (event) => {
        angle -= event.angleDelta.y
        const steps = angle / 120 | 0
        angle -= steps * 120
        if (steps !== 0)
            turned(steps)
    }
}
