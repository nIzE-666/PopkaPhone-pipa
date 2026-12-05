// Строка настройки «Прилив» (>= 56 dp): подпись, пояснение и правый слот для тумблера/кнопок.
import QtQuick
import Popka.Ui

Item {
    id: row
    property string title: ""
    property string subtitle: ""
    property bool divider: false
    default property alias control: slot.data

    implicitWidth: 600
    implicitHeight: Math.max(56, textCol.implicitHeight + 18, slot.implicitHeight + 16) + (divider ? 12 : 0)

    Rectangle {
        visible: row.divider
        anchors.left: parent.left
        anchors.right: parent.right
        y: 0
        height: 1
        color: ThemePriliv.rimSoft
    }

    Column {
        id: textCol
        anchors.left: parent.left
        anchors.right: slot.left
        anchors.rightMargin: 16
        anchors.verticalCenter: parent.verticalCenter
        anchors.verticalCenterOffset: row.divider ? 6 : 0
        spacing: 2

        Text {
            width: parent.width
            wrapMode: Text.WordWrap
            text: row.title
            font.family: ThemePriliv.fontBody
            font.pixelSize: 15
            font.weight: Font.DemiBold
            color: ThemePriliv.textPrimary
        }

        Text {
            visible: row.subtitle !== ""
            width: parent.width
            wrapMode: Text.WordWrap
            text: row.subtitle
            font.family: ThemePriliv.fontBody
            font.pixelSize: 13
            color: ThemePriliv.textSecondary
        }
    }

    Item {
        id: slot
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.verticalCenterOffset: row.divider ? 6 : 0
        implicitWidth: childrenRect.width
        implicitHeight: childrenRect.height
        width: implicitWidth
        height: implicitHeight
    }
}
