package com.popka.naomiphone.bootswitch;

import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicBoolean;

final class RootBootRequest {
    private static final String REBOOT_REQUESTED = "UBUNTU_TOUCH_REBOOT_REQUESTED";
    private static final int REPORT_LIMIT = 512;
    private static final long TIMEOUT_SECONDS = 20L;

    static void reboot(InputStream script, String sourceApk) throws IOException, InterruptedException {
        String command = "PATH=/system/bin:/system/xbin:/system_ext/bin:/product/bin:/vendor/bin "
                + "NAOMI_BOOT_SWITCH_APK='" + sourceApk.replace("'", "'\\''") + "' "
                + "/system/bin/sh -s -- ubuntu-touch";
        Process shell;
        try {
            shell = new ProcessBuilder("su", "-c", command).redirectErrorStream(true).start();
        } catch (IOException error) {
            throw new IOException("Для переключения нужен root-доступ через su.", error);
        }
        run(shell, script);
    }

    static void run(Process shell, InputStream script) throws IOException, InterruptedException {
        // Ограничиваем общее время (передача скрипта + чтение stdout + ожидание процесса)
        // параллельным сторожем, чтобы зависший su/HAL с открытым stdout не вешал диалог навсегда (F0072).
        final AtomicBoolean timedOut = new AtomicBoolean(false);
        final CountDownLatch finished = new CountDownLatch(1);
        final Thread caller = Thread.currentThread();
        final long deadlineNanos = System.nanoTime() + TimeUnit.SECONDS.toNanos(TIMEOUT_SECONDS);
        Thread watchdog = new Thread(() -> {
            try {
                if (!finished.await(TIMEOUT_SECONDS, TimeUnit.SECONDS)) {
                    timedOut.set(true);
                    shell.destroyForcibly();
                    caller.interrupt();
                }
            } catch (InterruptedException ignored) {
                // Нормальное завершение отменило сторожа.
            }
        }, "boot-switch-timeout");
        watchdog.setDaemon(true);
        watchdog.start();

        IOException sendError = null;
        boolean requested = false;
        StringBuilder report = new StringBuilder();
        try {
            try (OutputStream input = shell.getOutputStream()) {
                byte[] buffer = new byte[4096];
                for (int n; (n = script.read(buffer)) != -1; ) {
                    input.write(buffer, 0, n);
                }
            } catch (IOException error) {
                // При отказе в root канал ввода может закрыться раньше, чем придёт сообщение su.
                sendError = error;
            }

            try (BufferedReader output =
                    new BufferedReader(new InputStreamReader(shell.getInputStream(), StandardCharsets.UTF_8))) {
                for (String line; (line = output.readLine()) != null; ) {
                    if (line.trim().equals(REBOOT_REQUESTED)) {
                        requested = true;
                    } else if (report.length() < REPORT_LIMIT) {
                        report.append(line, 0, Math.min(line.length(), REPORT_LIMIT - report.length())).append('\n');
                    }
                }
            } catch (IOException error) {
                if (!timedOut.get()) {
                    throw error;
                }
            }

            try {
                long remainingNanos = Math.max(1L, deadlineNanos - System.nanoTime());
                if (!timedOut.get() && !shell.waitFor(remainingNanos, TimeUnit.NANOSECONDS)) {
                    timedOut.set(true);
                    shell.destroyForcibly();
                    shell.waitFor(2, TimeUnit.SECONDS);
                } else if (timedOut.get()) {
                    Thread.interrupted();
                    shell.waitFor(2, TimeUnit.SECONDS);
                }
            } catch (InterruptedException interrupted) {
                if (timedOut.get()) {
                    Thread.interrupted();
                    shell.waitFor(2, TimeUnit.SECONDS);
                } else {
                    throw interrupted;
                }
            }
        } finally {
            finished.countDown();
            watchdog.interrupt();
        }
        if (timedOut.get()) {
            Thread.interrupted();
            throw new IOException("Помощник переключения не ответил за " + TIMEOUT_SECONDS + " с.");
        }
        if (shell.exitValue() == 0 && requested) {
            return;
        }
        String detail = report.toString().trim();
        if (!detail.isEmpty()) {
            throw new IOException(detail);
        }
        if (sendError != null) {
            throw new IOException("Не удалось передать команду в su. Проверьте разрешение root-доступа.", sendError);
        }
        throw new IOException("Помощник не подтвердил запрос перезагрузки. Код " + shell.exitValue() + ".");
    }
}
