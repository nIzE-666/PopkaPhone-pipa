// Solaris Monolith LegacyKeyboardAdapter (shell_v2/adapters — quarantined Naomi.Ui/KeyboardPanel z:50):
// Switches seamlessly to the "solaris-light" palette in Day mode without mutating keyboard.ini,
// forwards rotation-aware window coordinates to naomiKeyboard.setRect(), and syncs effectiveInsetHeight.
import QtQuick
import Naomi.Ui as Ui
import Popka.Design

Item {
    id: adapter
    property bool built: false
    property real sceneRotation: 0

    readonly property bool visibleKeyboard: kbLoader.item !== null && kbLoader.item.panelVisible

    function ensureBuilt() {
        built = true
    }

    Connections {
        target: typeof naomiKeyboard !== "undefined" ? naomiKeyboard : null
        function onVisibleChanged() {
            if (naomiKeyboard && naomiKeyboard.visible)
                adapter.built = true
        }
    }

    Component.onCompleted: {
        if (typeof naomiKeyboard !== "undefined" && naomiKeyboard && naomiKeyboard.visible)
            built = true
    }

    Loader {
        id: kbLoader
        anchors.fill: parent
        active: adapter.built
        sourceComponent: Item {
            anchors.fill: parent
            readonly property bool panelVisible: kbPanel.visible

            Ui.KeyboardPanel {
                id: kbPanel
                tablet: true
                styleOverride: Tokens.isDay ? "solaris-light" : ""
                visible: ((typeof naomiPower === "undefined" || !naomiPower) || naomiPower.displayOn)
                         && visibleHeight > 0

                readonly property rect windowRect: (adapter.sceneRotation !== undefined && visible)
                    ? parent.mapToItem(null, Qt.rect(x, y, width, visibleHeight))
                    : Qt.rect(0, 0, 0, 0)

                onWindowRectChanged: {
                    if (typeof naomiKeyboard !== "undefined" && naomiKeyboard)
                        naomiKeyboard.setRect(windowRect.x, windowRect.y, windowRect.width, windowRect.height)
                }
                onEffectiveInsetHeightChanged: {
                    if (typeof naomiKeyboard !== "undefined" && naomiKeyboard)
                        naomiKeyboard.setInsetHeight(visible ? effectiveInsetHeight : 0)
                }
                onVisibleChanged: {
                    if (typeof naomiKeyboard !== "undefined" && naomiKeyboard)
                        naomiKeyboard.setInsetHeight(visible ? effectiveInsetHeight : 0)
                }
            }
        }
    }
}
