import QtQuick
import QtQuick.Shapes
import org.asteroid.controls
import org.asteroid.utils

// Where one is in a list: a mark that goes once around the bezel, as the finger does
Item {
    id: rim

    property real place // 0 to 1
    property bool shown
    readonly property real sweep: 22

    anchors.fill: parent
    opacity: shown ? 1 : 0
    visible: opacity > 0

    Behavior on opacity { NumberAnimation { duration: 250 } }

    // Only turned while one scrolls, not drawn again
    Item {
        anchors.centerIn: parent
        width: Dims.l(100)
        height: width
        visible: DeviceSpecs.hasRoundScreen
        rotation: rim.place * (360 - rim.sweep)

        Shape {
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer

            ShapePath {
                strokeColor: Style.manila
                strokeWidth: Dims.l(1.6)
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap

                PathAngleArc {
                    centerX: Dims.l(50)
                    centerY: Dims.l(50)
                    radiusX: Dims.l(48.4)
                    radiusY: Dims.l(48.4)
                    startAngle: -90
                    sweepAngle: rim.sweep
                }
            }
        }
    }

    Rectangle {
        visible: !DeviceSpecs.hasRoundScreen
        anchors.right: parent.right
        anchors.rightMargin: Dims.l(1)
        y: rim.place * (parent.height - height)
        width: Dims.l(1.6)
        height: Dims.l(14)
        radius: width / 2
        color: Style.manila
    }
}
