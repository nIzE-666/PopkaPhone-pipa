#!/bin/sh
# PopkaPhone (pipa) — установить оболочку на Xiaomi Pad 6 (от root) или убрать.
#   sudo sh install-shell.sh install     службы naomid и naomi-shell, автозапуск, repowerd — выкл.
#   sudo sh install-shell.sh uninstall   вернуть как было (кроме выключенного Lomiri — это lomiri.sh)
# Файлы берёт из того же каталога (их кладёт tools/pipa.py stage).
# Сама оболочка — сборка в /home/phablet/naomi/build (tools/pipa.py build); службе нужен только путь.
# Служба железа naomid работает от root — её программа копируется из сборки в $LIB (из домашней папки
# root ничего не запускает).
set -eu
SRC=$(cd "$(dirname "$0")" && pwd)
LIB=/usr/local/lib/naomi
UNITS=/etc/systemd/system          # на Ubuntu Touch — в разделе данных, пишется без remount
BUILD=/home/phablet/naomi/build
BUS_POLICY=/etc/dbus-1/system.d/org.naomi.Phone.conf
NM_WLAN1=/etc/NetworkManager/conf.d/90-naomi-wlan1.conf
# Пакеты, которых нет в системе, а оболочке-композитору нужны: Qt Wayland Compositor (библиотеки, QML,
# серверный плагин wayland-egl из qt6-wayland). Берутся .deb из кэша среды сборки (devroot.sh packages):
# той же версии, что в среде, без отдельного скачивания.
RUNTIME="libqt6waylandcompositor6 libqt6waylandcompositorxdgshell6 libqt6waylandcompositorpresentationtime6
  libqt6waylandcompositoriviapplication6 libqt6waylandcompositorwlshell6 libqt6wlshellintegration6
  qml6-module-qtwayland-compositor qt6-wayland"
DEBS=/userdata/naomi/devroot/var/cache/apt/archives

# Ставим только то, чего нет или другой версии: переустановка подменяет библиотеки под работающей
# оболочкой, их удалённые копии держат корень, и он не возвращается в «только чтение».
install_runtime() {
    files=""
    for p in $RUNTIME; do
        f=$(ls "$DEBS/${p}_"*_arm64.deb 2>/dev/null | sort -V | tail -1)
        [ -n "$f" ] || { echo "нет $p в $DEBS — сначала devroot.sh packages" >&2; exit 1; }
        [ "$(dpkg-query -W -f='${Version}' "$p" 2>/dev/null)" = "$(dpkg-deb -f "$f" Version)" ] || files="$files $f"
    done
    [ -z "$files" ] || dpkg -i $files >/dev/null
    echo "рантайм композитора: $(echo $RUNTIME | wc -w) пакетов, поставлено сейчас $(echo $files | wc -w)"
}

rw() {
    case ",$(findmnt -n -o OPTIONS /)," in *,rw,*) return ;; esac
    mount -o remount,rw / || { echo "install-shell: не удалось перемонтировать / в rw" >&2; exit 1; }
    trap 'rm -f "$LIB"/*.new "$LIB"/*.part "$UNITS"/*.new "$UNITS"/*.part 2>/dev/null || true; sync; mount -o remount,ro / || echo "внимание: корень остался на запись" >&2' EXIT
}

case "${1:-}" in
install)
    [ -x "$BUILD/naomid/naomid" ] || { echo "нет $BUILD/naomid/naomid — сначала соберите оболочку" >&2; exit 1; }
    TARGET=$(timeout 5 runuser -u phablet -- "$BUILD/naomid/naomid" --device)
    [ "$TARGET" = pipa ] || { echo "неподдерживаемое устройство: $TARGET (ожидается pipa)" >&2; exit 1; }
    rw
    # /var/log на pipa лежит на 52 ГБ /userdata: zz-90-naomi.conf перекрывает lxc-android-config.conf (500M).
    mkdir -p /etc/systemd/journald.conf.d
    rm -f /etc/systemd/journald.conf.d/pipa-size.conf /etc/systemd/journald.conf.d/90-naomi.conf
    printf '# НаомиФон (pipa): единый лимит журнала на /userdata\n[Journal]\nSystemMaxUse=100M\nRuntimeMaxUse=32M\n' \
        > /etc/systemd/journald.conf.d/zz-90-naomi.conf
    systemctl restart systemd-journald || true
    install_runtime
    mkdir -p "$LIB"
    install -m 755 "$SRC/shell-prepare" "$LIB/shell-prepare"
    install -m 755 "$SRC/naomi-telegram" "$LIB/naomi-telegram"
    install -m 755 "$SRC/naomi-deepseek" "$LIB/naomi-deepseek"
    install -m 755 "$BUILD/naomid/naomid" "$LIB/naomid"
    install -m 755 "$SRC/naomi-pipa-slot-switch" "$LIB/naomi-pipa-slot-switch"
    printf 'NAOMI_DEVICE=%s\n' "$TARGET" > "$LIB/device.env"

    # шина: имя org.naomi.Phone — только root, звать и слушать службу — только phablet и root
    cat > "$BUS_POLICY" <<'EOF'
<!-- НаомиФон — служба железа naomid (docs/NAOMID.md) -->
<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-BUS Bus Configuration 1.0//EN"
  "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig>
  <policy context="default">
    <deny send_destination="org.naomi.Phone"/>
    <deny receive_sender="org.naomi.Phone"/>
  </policy>
  <policy user="root">
    <allow own="org.naomi.Phone"/>
    <allow send_destination="org.naomi.Phone"/>
    <allow receive_sender="org.naomi.Phone"/>
  </policy>
  <policy user="phablet">
    <allow send_destination="org.naomi.Phone"/>
    <allow receive_sender="org.naomi.Phone"/>
  </policy>
</busconfig>
EOF
    systemctl reload dbus

    cat > "$UNITS/naomid.service" <<'EOF'
# НаомиФон — служба железа (docs/NAOMID.md)
[Unit]
Description=NaomiPhone hardware service
After=dbus.service NetworkManager.service ofono.service upower.service bluetooth.service
Before=naomi-shell.service

[Service]
Type=dbus
BusName=org.naomi.Phone
EnvironmentFile=/usr/local/lib/naomi/device.env
# звук — в сеансе phablet: службе нужен его ключ PulseAudio, причём открываемый на запись (иначе
# libpulse его не берёт), а дом ей — только читать. Копия ключа — в /run/naomid (до запуска, без ограничений)
RuntimeDirectory=naomid
RuntimeDirectoryMode=0700
ExecStartPre=-+/usr/bin/install -m 600 /home/phablet/.config/pulse/cookie /run/naomid/pulse-cookie
ExecStart=/usr/local/lib/naomi/naomid
Restart=on-failure
RestartSec=1
NoNewPrivileges=yes
ProtectHome=read-only
PrivateTmp=yes

[Install]
WantedBy=multi-user.target
EOF
    cat > "$UNITS/naomi-shell.service" <<'EOF'
# PopkaPhone (pipa) — оболочка (docs/SHELL.md, «Служба»)
[Unit]
Description=NaomiPhone shell
After=lxc-android-config.service user@32011.service naomi-pipa-awake.service
Wants=lxc-android-config.service user@32011.service naomi-pipa-awake.service
Conflicts=repowerd.service
StartLimitIntervalSec=60
StartLimitBurst=4

[Service]
Type=simple
Nice=-5
User=phablet
Group=phablet
SupplementaryGroups=android_input android_graphics video audio input
WorkingDirectory=/home/phablet/naomi
Environment=LANG=C.UTF-8 LC_ALL=C.UTF-8
Environment=EGL_PLATFORM=hwcomposer QT_QPA_PLATFORM=eglfs QT_QPA_EGLFS_INTEGRATION=eglfs_naomi
Environment=QT_PLUGIN_PATH=/home/phablet/naomi/build/plugins
Environment=XDG_RUNTIME_DIR=/run/user/32011 DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/32011/bus
Environment=QSG_RHI_SHADER_CACHE_PATH=/userdata/naomi/cache/shaders
Environment=QML_DISK_CACHE_PATH=/userdata/naomi/cache/qml
Environment=NAOMI_WEB_NO_SPARE=1
EnvironmentFile=/usr/local/lib/naomi/device.env
EnvironmentFile=-/home/phablet/naomi/shell.env
ExecStartPre=+/usr/local/lib/naomi/shell-prepare
ExecStart=/home/phablet/naomi/build/app/naomi-shell
# Оболочка закрепляет в памяти свой код (shell/app/code_pin.h): под нехватку памяти он не уходит на диск
LimitMEMLOCK=infinity
LimitRTPRIO=20
LimitNICE=-10
# Группа процессов службы — оболочке: программы стола (браузер) живут в её подгруппе desk, и стол без зрителя
# замораживает их ядром (docs/DESKTOP.md, «Выключатель»). Перед остановкой — оттаять: замороженная программа SIGTERM
# не прочтёт, и остановка (и перезапуск после падения) ждала бы её до SIGKILL
Delegate=yes
ExecStop=-+/bin/sh -c 'for f in /sys/fs/cgroup/system.slice/naomi-shell.service/desk/cgroup.freeze /sys/fs/cgroup/system.slice/naomi-shell.service/desk/*/cgroup.freeze /sys/fs/cgroup/system.slice/naomi-shell.service/apps/*/cgroup.freeze; do [ -w "$f" ] && echo 0 > "$f" 2>/dev/null || true; done'
ExecStopPost=-+/bin/sh -c 'for f in /sys/fs/cgroup/system.slice/naomi-shell.service/desk/cgroup.freeze /sys/fs/cgroup/system.slice/naomi-shell.service/desk/*/cgroup.freeze /sys/fs/cgroup/system.slice/naomi-shell.service/apps/*/cgroup.freeze; do [ -w "$f" ] && echo 0 > "$f" 2>/dev/null || true; done'
TimeoutStopSec=8
Restart=on-failure
RestartSec=1
# 75 — оболочка просит перезапуск (новая ширина кадра из «Настроек»): не падение
RestartForceExitStatus=75
SuccessExitStatus=75

[Install]
WantedBy=graphical.target
EOF
    # Держим только перехват кнопки питания (naomi-shell сама гасит/будит экран);
    # kernel wake_lock и глубокий сон динамически ведёт naomid (Perf).
    cat > "$UNITS/naomi-pipa-awake.service" <<'EOF'
[Unit]
Description=Keep power key owned by NaomiPhone shell on Xiaomi Pad 6
After=systemd-logind.service
PartOf=naomi-shell.service
StopWhenUnneeded=yes

[Service]
ExecStart=/usr/bin/systemd-inhibit --what=handle-power-key --mode=block --who=NaomiPhone --why "Tablet power button" /usr/bin/sleep infinity
EOF
    # Второй Wi-Fi интерфейс wlan1 на pipa не используется — не даём NM тратить энергию на его сканирование.
    mkdir -p /etc/NetworkManager/conf.d
    printf '%s\n' '# НаомиФон (pipa): wlan1 не занят — без фоновых сканов' '[keyfile]' \
        'unmanaged-devices=interface-name:wlan1' > "$NM_WLAN1"
    nmcli general reload conf >/dev/null 2>&1 || true
    nmcli device set wlan1 managed no >/dev/null 2>&1 || true
    # Чистый сброс буферов userdata.img (loop0) и f2fs /mnt/android-host-data перед ребутом в One UI (_a).
    mkdir -p /usr/lib/systemd/system-shutdown
    cat > /usr/lib/systemd/system-shutdown/naomi-pipa-sync <<'EOF'
#!/bin/sh
/bin/sync 2>/dev/null || sync 2>/dev/null || true
mount -o remount,ro /userdata 2>/dev/null || true
mount -o remount,ro /mnt/android-host-data 2>/dev/null || true
/bin/sync 2>/dev/null || sync 2>/dev/null || true
exit 0
EOF
    chmod 755 /usr/lib/systemd/system-shutdown/naomi-pipa-sync
    # Маскируем конфликтующие и ненужные на Wi-Fi-планшете без NFC службы Ubuntu Touch:
    # keep-display-on-during-boot тянет repowerd; dpkg-db-backup падает на RO-корне;
    # nfcd (нет NFC) и ofono (нет сотового модема) зря жгли CPU и будили ядра.
    systemctl mask repowerd.service keep-display-on-during-boot.service >/dev/null 2>&1 || true
    systemctl stop motd-news.timer dpkg-db-backup.timer nfcd.service ofono.service >/dev/null 2>&1 || true
    systemctl mask motd-news.timer dpkg-db-backup.timer dpkg-db-backup.service nfcd.service ofono.service >/dev/null 2>&1 || true
    systemctl daemon-reload
    systemctl enable naomid.service naomi-shell.service >/dev/null 2>&1 || true
    systemctl restart naomid.service
    echo "pipa: установлено naomid ($(systemctl is-active naomid)), naomi-shell (автозапуск); repowerd/nfcd/ofono/dpkg-db-backup выключены"
    ;;
uninstall)
    rw
    systemctl disable --now naomi-shell.service naomid.service >/dev/null 2>&1 || true
    systemctl stop naomi-pipa-awake.service >/dev/null 2>&1 || true
    rm -f "$UNITS/naomi-shell.service" "$UNITS/naomid.service" "$UNITS/naomi-pipa-awake.service" \
          "$BUS_POLICY" "$NM_WLAN1" /usr/lib/systemd/system-shutdown/naomi-pipa-sync \
          /etc/systemd/journald.conf.d/90-naomi.conf /etc/systemd/journald.conf.d/zz-90-naomi.conf
    rm -rf "$LIB"
    systemctl unmask repowerd.service keep-display-on-during-boot.service motd-news.timer \
                     dpkg-db-backup.timer dpkg-db-backup.service nfcd.service ofono.service >/dev/null 2>&1 || true
    nmcli general reload conf >/dev/null 2>&1 || true
    nmcli device set wlan1 managed yes >/dev/null 2>&1 || true
    systemctl daemon-reload
    systemctl reload dbus
    echo "pipa: убрано; repowerd вернётся при загрузке"
    ;;
*)
    echo "использование: $0 install|uninstall" >&2
    exit 2
    ;;
esac
