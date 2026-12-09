// Значок файла «Файлов» — лёгкий GPU-рендер на Rectangle-примитивах без векторных кривых:
// в коробке 96 × 74; папка — фирменный контур с язычком и линией крышки; файл — лист с
// уголком и типом моно-капсом (ZIP, TXT…); фото — асинхронной миниатюрой; звёздочка — в углу.
import QtQuick
import ".."

Item {
    id: icon
    property bool dir
    property string ext
    property bool starred
    property bool image
    property string path
    property real k: 1
    property bool dim: false
    width: 96 * k
    height: 74 * k
    readonly property real a: dim ? 0.5 : 1

    // Папка (Rectangle + язычок, нулевая нагрузка кривых -> 120/144 Гц скролл в больших папках)
    Item {
        visible: icon.dir
        anchors.fill: parent
        opacity: icon.a

        // Язычок папки
        Rectangle {
            x: 14 * icon.k
            y: 14 * icon.k
            width: 30 * icon.k
            height: 11 * icon.k
            radius: Math.max(2, 4 * icon.k)
            color: DeskStyle.amberA(0.14)
            border.width: 1.3
            border.color: DeskStyle.amberA(0.85)
        }
        // Тело папки
        Rectangle {
            x: 14 * icon.k
            y: 20 * icon.k
            width: 68 * icon.k
            height: 46 * icon.k
            radius: Math.max(2, 5 * icon.k)
            color: DeskStyle.amberA(0.09)
            border.width: 1.4
            border.color: DeskStyle.amberA(0.85)

            // Внутренняя линия крышки
            Rectangle {
                x: 2
                y: 8 * icon.k
                width: parent.width - 4
                height: 1
                color: DeskStyle.amberA(0.35)
            }
        }
    }

    // Лист документа (Rectangle + уголок)
    Item {
        visible: !icon.dir && !thumb.ready
        anchors.fill: parent
        opacity: icon.a

        Rectangle {
            x: 28 * icon.k
            y: 6 * icon.k
            width: 40 * icon.k
            height: 64 * icon.k
            radius: Math.max(2, 4 * icon.k)
            color: Qt.rgba(175 / 255, 189 / 255, 216 / 255, 0.06)
            border.width: 1.2
            border.color: Qt.rgba(175 / 255, 189 / 255, 216 / 255, 0.55)

            // Загнутый уголок справа сверху
            Rectangle {
                anchors.right: parent.right
                anchors.top: parent.top
                width: 11 * icon.k
                height: 11 * icon.k
                radius: Math.max(1, 2 * icon.k)
                color: Qt.rgba(175 / 255, 189 / 255, 216 / 255, 0.16)
                border.width: 1
                border.color: Qt.rgba(175 / 255, 189 / 255, 216 / 255, 0.55)
            }
        }
    }

    Text {   // тип файла на листе: моно-капс, 10 (длинный — 8,5), разрядка 1
        visible: !icon.dir && !thumb.ready && icon.k === 1 && icon.ext !== ""
        x: 48 - implicitWidth / 2
        y: 44 - implicitHeight / 2
        text: icon.ext
        font.family: DeskStyle.mono
        font.pixelSize: icon.ext.length > 4 ? 8.5 : 10
        font.letterSpacing: 1
        color: Qt.rgba(243 / 255, 246 / 255, 255 / 255, 0.85 * icon.a)
    }

    // Фото — асинхронной миниатюрой, вписанной в коробку
    Image {
        id: thumb
        readonly property bool ready: status === Image.Ready
        visible: ready
        anchors.centerIn: parent
        width: (96 - 4) * icon.k
        height: (74 - 2) * icon.k
        fillMode: Image.PreserveAspectFit
        source: icon.image ? "file://" + encodeURIComponent(icon.path).replace(/%2F/g, "/") : ""
        sourceSize: Qt.size(192, 144)
        asynchronous: true
        cache: true
        opacity: icon.a
    }

    // Звёздочка «в избранном»: в углу папки, листа или фото
    Glyph {
        visible: icon.starred && icon.k === 1
        kind: "star"
        fill: true
        unit: 7.5 / 6
        line: 1.6
        color: DeskStyle.amber
        x: icon.dir ? 81 : thumb.ready ? thumb.x + (thumb.width + thumb.paintedWidth) / 2 - 1 : 67
        y: icon.dir ? 15 : thumb.ready ? thumb.y + (thumb.height - thumb.paintedHeight) / 2 + 1 : 7
    }
}
