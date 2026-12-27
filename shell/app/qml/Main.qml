// PopkaPhone (pipa) — корень: Wayland-композитор. Программы — отдельные процессы (клиенты Wayland на сокете
// naomiWaylandSocket); их окна отображаются оболочкой планшета (TabletShell.qml / legacy Desktop.qml).
// Ввод текста в программы — протоколы text-input: клавиатура оболочки (Keyboard.qml) печатает в окно
// программы так же, как в свои поля.
import QtQuick
import QtQuick.Window
import QtWayland.Compositor
import QtWayland.Compositor.XdgShell
import Naomi.Ui
import Naomi.Shell

// ShellCompositor — WaylandCompositor Qt с общим буфером обмена оболочки и программ (shell_compositor.h)
ShellCompositor {
    id: compositor
    socketName: naomiWaylandSocket
    property alias displayOutput: primaryOutput

    WaylandOutput {
        id: primaryOutput
        sizeFollowsWindow: false
        window: Window {
            visible: false
            color: naomiSolaris.activeShellMode === "legacy" ? Theme.canvas
                 : (naomiSolaris.activeShellMode === "tablet" ? "#0C1426" : naomiSolaris.rootBackdropColor)
        }
    }

    XdgShell {
        // окно Android (Waydroid) — в AndroidApps; все остальные окна клиентов — в оконную систему планшета
        onToplevelCreated: (toplevel, xdgSurface) => {
            const pid = xdgSurface.surface.client.processId
            if (naomiAndroid.isAndroid(pid))
                naomiAndroid.window(toplevel, xdgSurface)
            else
                naomiApps.deskWindow(toplevel, xdgSurface)
        }
    }
    TextInputManager {}
    TextInputManagerV3 {}
    QtTextInputMethodManager {}
}
