// Solaris Monolith LegacyTermAdapter (shell_v2/adapters — quarantined desktop/term wrapper):
// Wraps desktop/term/TermWindow with frozen stableArea, TermState, unclipped textMenu/tabMenu,
// pendingTermCommand delivery, and direct TermView focus (preserving StreamInput commandKeys === true).
import QtQuick
import "../stage"
import "../../desktop/term"
import "../../desktop/web"

ShellWindowHost {
    id: host

    property QtObject legacySettings: null
    property string pendingTermCommand: ""
    property int _pendingAttempts: 0
    property var _menuItem: null
    property real _committedW: 0
    property real _committedH: 0

    _ready: true
    _prefersChromeless: false
    _supportsSplit: true
    _supportsPip: false
    _rawSurfaceItem: termWin.view
    windowTitle: "Терминал"

    function commitStableArea() {
        if (host.liveResizing || !host.hosted)
            return
        const nw = Math.round(host.width)
        const nh = Math.round(host.height)
        if (nw <= 0 || nh <= 0)
            return
        if (nw === _committedW && nh === _committedH)
            return
        _committedW = nw
        _committedH = nh
        stableArea.width = nw
        stableArea.height = nh
    }

    onWidthChanged: if (!liveResizing) commitStableArea()
    onHeightChanged: if (!liveResizing) commitStableArea()
    onLiveResizingChanged: if (!liveResizing) commitStableArea()
    onHostedChanged: if (hosted && !liveResizing) commitStableArea()

    function takeFocus() {
        // Focus TermView directly so StreamInput sees TermView::commandKeys === true
        termWin.takeFocus()
    }

    function requestClose(force) {
        if (force && typeof naomiTerm !== "undefined" && naomiTerm)
            naomiTerm.quit()
        termWin.close()
    }

    function canAcceptDrop() {
        return true
    }

    function handleFileDrop(localPt, paths) {
        termWin.dropAt(localPt, paths)
        return true
    }

    function queueCommand(cmd) {
        if (!cmd)
            return
        pendingTermCommand = cmd
        _pendingAttempts = 0
        pendingCmdTimer.restart()
    }

    function closeMenus() {
        if (_menuItem)
            _menuItem.close()
    }

    function ensureMenu() {
        if (_menuItem)
            return
        const layer = (host.shellBridge && host.shellBridge.webOverlayLayer) ? host.shellBridge.webOverlayLayer : host
        _menuItem = termMenuComp.createObject(layer, { bounds: layer })
        _menuItem.picked.connect((action) => {
            if (action === "pin" && typeof naomiTerm !== "undefined" && naomiTerm) {
                const t = naomiTerm.tabs.find(o => o.id === _menuItem.tabId)
                naomiTerm.pin(_menuItem.tabId, !(t && t.pinned))
            } else if (action === "rename") {
                termState.startRename(_menuItem.tabId)
            } else if (action === "duplicate" && typeof naomiTerm !== "undefined" && naomiTerm) {
                naomiTerm.duplicate(_menuItem.tabId)
            } else if (action === "close") {
                termState.close(_menuItem.tabId)
            } else if (action === "copy") {
                termWin.view.copy()
            } else if (action === "paste") {
                termWin.view.paste()
            }
        })
        _menuItem.dismissed.connect(() => {
            if (host.active && termState.renaming < 0)
                host.takeFocus()
        })
    }

    Component {
        id: termMenuComp
        WebMenu {
            property int tabId: -1
            z: 20
        }
    }

    Timer {
        id: pendingCmdTimer
        interval: 220
        repeat: true
        onTriggered: {
            if (!host.pendingTermCommand) {
                stop()
                return
            }
            if (termWin.view && typeof naomiTerm !== "undefined" && naomiTerm && naomiTerm.tabs.length > 0) {
                const cmd = host.pendingTermCommand
                host.pendingTermCommand = ""
                host._pendingAttempts = 0
                stop()
                termWin.view.sendRaw(cmd + "\n")
                return
            }
            if (++host._pendingAttempts >= 25) {
                host.pendingTermCommand = ""
                host._pendingAttempts = 0
                stop()
            }
        }
    }

    Component.onCompleted: {
        commitStableArea()
        if (host.shellBridge && typeof host.shellBridge.registerMenuCloser === "function")
            host.shellBridge.registerMenuCloser(host.taskId, () => host.closeMenus())
    }

    Component.onDestruction: {
        if (host.shellBridge && typeof host.shellBridge.unregisterMenuCloser === "function")
            host.shellBridge.unregisterMenuCloser(host.taskId)
        if (_menuItem) { _menuItem.destroy(); _menuItem = null }
    }

    TermState {
        id: termState
        onRaiseRequested: host.activated(host.taskId)
        onTabMenu: (id) => {
            host.ensureMenu()
            if (!host._menuItem || typeof naomiTerm === "undefined" || !naomiTerm)
                return
            const t = naomiTerm.tabs.find(o => o.id === id)
            if (!t)
                return
            const pt = (host.shellBridge && host.shellBridge.pointer) ? host.shellBridge.pointer : Qt.point(host.width * 0.5, 48)
            host._menuItem.tabId = id
            host._menuItem.show(pt.x, pt.y, [
                { text: t.pinned ? "Открепить" : "Закрепить", tone: "on", action: "pin" },
                { text: "Переименовать", tone: "off", action: "rename" },
                { text: "Дублировать", tone: "off", action: "duplicate" },
                { text: "Закрыть вкладку", tone: "bad", action: "close" }
            ])
        }
    }

    Connections {
        target: typeof naomiTerm !== "undefined" ? naomiTerm : null
        function onFinished() {
            termState.renaming = -1
            termWin.close()
        }
    }

    Item {
        id: stableArea
        x: 0
        y: 0
        width: 1280
        height: 800

        TermWindow {
            id: termWin
            st: termState
            area: stableArea
            box: Qt.rect(0, 0, stableArea.width, stableArea.height)
            maximized: true
            tabletHosted: true
            panelMode: false
            active: host.active
            minimized: !host.hosted
            fontSize: (host.legacySettings && host.legacySettings.term) ? host.legacySettings.term.fontSize : 15
            extraKeysMode: (host.legacySettings && host.legacySettings.ui) ? host.legacySettings.ui.extraKeysMode : 0
            onFontSizePicked: (sz) => {
                if (host.legacySettings && host.legacySettings.term)
                    host.legacySettings.term.fontSize = sz
            }
            onActivated: host.activated(host.taskId)
            onClosed: host.closeCompleted(host.taskId)
            onCloseClicked: (mods) => {
                if (mods & Qt.ShiftModifier) {
                    if (typeof naomiTerm !== "undefined" && naomiTerm)
                        naomiTerm.quit()
                    termWin.close()
                } else if (typeof naomiWM !== "undefined" && naomiWM) {
                    naomiWM.showHome()
                }
            }
            onTextMenu: {
                host.ensureMenu()
                if (!host._menuItem)
                    return
                const pt = (host.shellBridge && host.shellBridge.pointer) ? host.shellBridge.pointer : Qt.point(host.width * 0.5, host.height * 0.5)
                host._menuItem.tabId = -1
                host._menuItem.show(pt.x, pt.y, [
                    { text: "Копировать", tone: termWin.view.hasSelection ? "on" : "off", action: "copy" },
                    { text: "Вставить", tone: "off", action: "paste" }
                ])
            }
        }
    }
}
