#include <QDir>
#include <QFile>
#include <QLocalServer>
#include <QLocalSocket>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "theme.h"
#include "translator.h"

class ScreensTests : public QObject {
    Q_OBJECT

private slots:
    void cleanScaleFollowsHyprland120Rule() {
        // 3840x2160 divides evenly by 1.5 (2560x1440) and 2.0 (1920x1080).
        QCOMPARE(Backend::cleanScale(1.5, 3840, 2160), 1.5);
        QCOMPARE(Backend::cleanScale(2.0, 3840, 2160), 2.0);
        // 1920x1080 has clean scale 1.25 (1536x864) and 1.5 (1280x720) and 1.6 (1200x675).
        QCOMPARE(Backend::cleanScale(1.25, 1920, 1080), 1.25);
        QCOMPARE(Backend::cleanScale(1.6, 1920, 1080), 1.6);
        // 2560x1440 at 1.25 -> 2048x1152 (exact integer logical pixels).
        const double s = Backend::cleanScale(1.25, 2560, 1440);
        QCOMPARE(s, 1.25);
    }

    void parsesHyprctlJsonAndDeduplicatesModes() {
        const QByteArray json = R"([
            {
                "id": 0,
                "name": "DP-1",
                "description": "Lenovo Legion 27U-10",
                "make": "Lenovo",
                "model": "Legion 27U-10",
                "serial": "ABC123",
                "width": 3840,
                "height": 2160,
                "refreshRate": 159.98,
                "x": 0,
                "y": 0,
                "scale": 1.5,
                "transform": 0,
                "focused": true,
                "disabled": false,
                "vrr": true,
                "currentFormat": "XRGB2101010",
                "availableModes": [
                    "3840x2160@160.00Hz",
                    "3840x2160@159.98Hz",
                    "3840x2160@60.00Hz",
                    "1920x1080@60.00Hz"
                ]
            },
            {
                "id": 1,
                "name": "HDMI-A-1",
                "description": "Secondary",
                "width": 2560,
                "height": 1440,
                "refreshRate": 120.0,
                "x": 2560,
                "y": 0,
                "scale": 1.0,
                "transform": 1,
                "focused": false,
                "disabled": false,
                "mirrorOf": "none",
                "vrr": false,
                "currentFormat": "XRGB8888",
                "availableModes": ["2560x1440@120.00Hz"]
            }
        ])";

        QString err;
        const auto list = Backend::parseHyprctlMonitorsJson(json, &err);
        QVERIFY2(err.isEmpty(), qPrintable(err));
        QCOMPARE(list.size(), 2);

        QCOMPARE(list[0].name, QString("DP-1"));
        QCOMPARE(list[0].logicalWidth(), 2560);
        QCOMPARE(list[0].logicalHeight(), 1440);
        QCOMPARE(list[0].vrr, 1);
        QCOMPARE(list[0].bitdepth, 10);
        // 160.00Hz and 159.98Hz deduplicate within 0.05Hz.
        QCOMPARE(list[0].availableModes.size(), 3);

        // Rotated 90 degrees swaps logical width and height.
        QCOMPARE(list[1].logicalWidth(), 1440);
        QCOMPARE(list[1].logicalHeight(), 2560);
        QVERIFY(list[1].mirrorOf.isEmpty());
        QCOMPARE(list[1].bitdepth, 8);
    }

    void rejectsUnsafeMonitorNames() {
        QVERIFY(Backend::isSafeMonitorName("DP-1"));
        QVERIFY(Backend::isSafeMonitorName("HDMI-A-1"));
        QVERIFY(Backend::isSafeMonitorName("eDP-1"));
        QVERIFY(!Backend::isSafeMonitorName("DP-1\"); os.execute(\"id\") --"));
        QVERIFY(!Backend::isSafeMonitorName("DP 1"));
        QVERIFY(!Backend::isSafeMonitorName(""));
    }

    void generatesAndMergesMonitorsLuaCleanly() {
        const QString existing =
            "-- User comment\n"
            "local omarchy_monitor_scale = \"auto\"\n"
            "hl.monitor({ output = \"\", mode = \"preferred\", position = \"auto\", scale = omarchy_monitor_scale })\n"
            "hl.monitor({ output = \"DP-1\", mode = \"1920x1080@60\", position = \"0x0\", scale = 1 })\n"
            "\n"
            "local omarchy_gdk_scale = 1\n"
            "hl.env(\"GDK_SCALE\", tostring(omarchy_gdk_scale))\n";

        MonitorState dp1;
        dp1.name = "DP-1";
        dp1.width = 3840;
        dp1.height = 2160;
        dp1.refreshRate = 160.0;
        dp1.x = 0;
        dp1.y = 0;
        dp1.scale = 2.0;
        dp1.vrr = 2;
        dp1.bitdepth = 10;

        MonitorState hdmi;
        hdmi.name = "HDMI-A-1";
        hdmi.width = 2560;
        hdmi.height = 1440;
        hdmi.refreshRate = 120.0;
        hdmi.x = 1920;
        hdmi.y = 0;
        hdmi.scale = 1.6;
        hdmi.transform = 1;

        const QString merged = Backend::mergeMonitorsLua(existing, {dp1, hdmi});
        QVERIFY(merged.contains("-- User comment"));
        QVERIFY(merged.contains(R"(hl.monitor({ output = "", mode = "preferred", position = "auto", scale = omarchy_monitor_scale }))"));
        QVERIFY(merged.contains(R"(hl.monitor({ output = "DP-1", mode = "3840x2160@160.00", position = "0x0", scale = 2, vrr = 2, bitdepth = 10 }))"));
        QVERIFY(merged.contains(R"(hl.monitor({ output = "HDMI-A-1", mode = "2560x1440@120.00", position = "1920x0", scale = 1.6, transform = 1 }))"));
        // Lowest active scale is 1.6 -> rounded integer GDK_SCALE = 2.
        QVERIFY(merged.contains("local omarchy_gdk_scale = 2"));
        // Old DP-1 rule must be replaced, not duplicated.
        QCOMPARE(merged.count("output = \"DP-1\""), 1);
    }

    void magneticSnapAndUndoRedoWork() {
        QTemporaryDir dir;
        Backend backend({}, dir.filePath("monitors.lua"), dir.filePath("profiles.json"));
        backend.loadDemoMonitors();

        // DP-1 is at (0,0) with logical size 2560x1440.
        // Moving HDMI-A-1 near x=2550 should snap to x=2560 and y=0 (within 28px).
        const auto pos = backend.moveMonitor(1, 2550, 12, true, true);
        QCOMPARE(pos.value("x").toInt(), 2560);
        QCOMPARE(pos.value("y").toInt(), 0);
        QVERIFY(backend.dirty());
        QVERIFY(backend.canUndo());

        backend.undo();
        QCOMPARE(backend.monitors().at(1).toMap().value("y").toInt(), -240);
        QVERIFY(backend.canRedo());

        backend.redo();
        QCOMPARE(backend.monitors().at(1).toMap().value("y").toInt(), 0);
    }

    void cannotDisableLastActiveDisplay() {
        QTemporaryDir dir;
        Backend backend({}, dir.filePath("monitors.lua"), dir.filePath("profiles.json"));
        backend.loadDemoMonitors();

        backend.setMonitorDisabled(1, true);
        backend.setMonitorDisabled(2, true);
        QCOMPARE(backend.enabledCount(), 1);

        backend.setMonitorDisabled(0, true);
        QCOMPARE(backend.enabledCount(), 1);
        QVERIFY(!backend.errorMessage().isEmpty());
    }

    void applyLiveRevertAndAtomicSaveWithFakeHyprctl() {
        QTemporaryDir dir;
        const QString logFile = dir.filePath("hyprctl.log");
        const QString fakeHyprctl = dir.filePath("hyprctl");
        const QString monitorsLua = dir.filePath("monitors.lua");

        const QByteArray script =
            "#!/bin/sh\n"
            "printf '%s\\n' \"$*\" >> '" + logFile.toUtf8() + "'\n"
            "if [ \"$1\" = \"monitors\" ]; then\n"
            "  cat <<'EOF'\n"
            "[{\"id\":0,\"name\":\"DP-1\",\"description\":\"Test 4K\",\"width\":3840,\"height\":2160,\"refreshRate\":60.0,\"x\":0,\"y\":0,\"scale\":1.5,\"transform\":0,\"focused\":true,\"disabled\":false,\"availableModes\":[\"3840x2160@60.00Hz\",\"2560x1440@60.00Hz\"]}]\n"
            "EOF\n"
            "  exit 0\n"
            "fi\n"
            "echo ok\n";
        write(fakeHyprctl, script);
        QVERIFY(QFile::setPermissions(fakeHyprctl, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

        Backend backend(fakeHyprctl, monitorsLua, dir.filePath("profiles.json"));
        QVERIFY(backend.refresh());
        QVERIFY(backend.hyprlandConnected());
        QCOMPARE(backend.monitors().size(), 1);

        backend.setMonitorScale(0, 2.0);
        QVERIFY(backend.applyLive());
        QVERIFY(backend.pendingRevert());
        QVERIFY(backend.revertSecondsLeft() > 0);

        // Revert restores scale 1.5.
        QVERIFY(backend.revertApplied());
        QVERIFY(!backend.pendingRevert());
        QCOMPARE(backend.monitors().at(0).toMap().value("scale").toDouble(), 1.5);

        // Save writes monitors.lua atomically.
        backend.setMonitorScale(0, 2.0);
        QVERIFY(backend.saveToConfig());
        QFile saved(monitorsLua);
        QVERIFY(saved.open(QIODevice::ReadOnly));
        const QString content = QString::fromUtf8(saved.readAll());
        QVERIFY(content.contains("output = \"DP-1\""));
        QVERIFY(content.contains("scale = 2"));
    }

    void profilesSaveLoadAndDelete() {
        QTemporaryDir dir;
        const QString profilesPath = dir.filePath("profiles.json");
        Backend backend({}, dir.filePath("monitors.lua"), profilesPath);
        backend.loadDemoMonitors();

        backend.setMonitorScale(0, 2.0);
        backend.moveMonitor(1, 1920, 0, false, true);
        QVERIFY(backend.saveProfile("Desk 4K"));
        QCOMPARE(backend.profiles().size(), 1);

        backend.setMonitorScale(0, 1.0);
        QVERIFY(backend.loadProfile("Desk 4K"));
        QCOMPARE(backend.monitors().at(0).toMap().value("scale").toDouble(), 2.0);
        QCOMPARE(backend.monitors().at(1).toMap().value("x").toInt(), 1920);

        QVERIFY(backend.deleteProfile("Desk 4K"));
        QCOMPARE(backend.profiles().size(), 0);
    }

    void hotplugSocketRefreshesAndAutoAppliesProfile() {
        QTemporaryDir dir;
        const QString sockPath = dir.filePath("socket2.sock");
        const QString logFile = dir.filePath("hyprctl.log");
        const QString fakeHyprctl = dir.filePath("hyprctl");

        QLocalServer server;
        QVERIFY(server.listen(sockPath));

        const QByteArray script =
            "#!/bin/sh\n"
            "printf '%s\\n' \"$*\" >> '" + logFile.toUtf8() + "'\n"
            "if [ \"$1\" = \"monitors\" ]; then\n"
            "  cat <<'EOF'\n"
            "[{\"id\":0,\"name\":\"DP-1\",\"description\":\"Studio 27U\",\"make\":\"Acme\",\"model\":\"Studio 27U\",\"serial\":\"S42\",\"width\":3840,\"height\":2160,\"refreshRate\":60.0,\"x\":0,\"y\":0,\"scale\":1.0,\"transform\":0,\"focused\":true,\"disabled\":false,\"availableModes\":[\"3840x2160@60.00Hz\"]}]\n"
            "EOF\n"
            "  exit 0\n"
            "fi\n"
            "if [ \"$1\" = \"hyprsunset\" ]; then\n"
            "  echo 6500\n"
            "  exit 0\n"
            "fi\n"
            "echo ok\n";
        write(fakeHyprctl, script);
        QVERIFY(QFile::setPermissions(fakeHyprctl, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

        Backend backend(fakeHyprctl, dir.filePath("monitors.lua"), dir.filePath("profiles.json"), sockPath, "/nonexistent");
        QTRY_VERIFY(backend.hotplugConnected());
        QTRY_VERIFY(server.hasPendingConnections());
        QLocalSocket *peer = server.nextPendingConnection();
        QVERIFY(peer != nullptr);

        QVERIFY(backend.refresh());
        backend.setMonitorScale(0, 2.0);
        QVERIFY(backend.saveProfile("Desk Auto", true));
        // Reset draft back to scale=1.0 so draft is clean before hotplug event.
        QVERIFY(backend.refresh());
        QCOMPARE(backend.monitors().at(0).toMap().value("scale").toDouble(), 1.0);

        // Emit hotplug event: backend should refresh and auto-apply "Desk Auto" (scale=2.0).
        peer->write("monitoraddedv2>>0,DP-1,Studio 27U\n");
        peer->flush();
        QTRY_COMPARE(backend.monitors().at(0).toMap().value("scale").toDouble(), 2.0);

        // Now make dirty edits and emit another hotplug event: must not clobber draft!
        backend.setMonitorScale(0, 1.5);
        QVERIFY(backend.dirty());
        peer->write("monitorremovedv2>>1,HDMI-A-1,Secondary\n");
        peer->flush();
        QTRY_VERIFY(backend.hotplugPending());
        QCOMPARE(backend.monitors().at(0).toMap().value("scale").toDouble(), 1.5);
    }

    void brightnessAndNightLightReadAndWrite() {
        QTemporaryDir dir;
        const QString bLog = dir.filePath("brightness.log");
        const QString hLog = dir.filePath("hyprctl.log");
        const QString fakeBright = dir.filePath("omarchy-brightness-display");
        const QString fakeHyprctl = dir.filePath("hyprctl");

        write(fakeBright,
              "#!/bin/sh\n"
              "printf '%s\\n' \"$*\" >> '" + bLog.toUtf8() + "'\n"
              "if [ $# -le 3 ]; then echo 68; fi\n");
        QVERIFY(QFile::setPermissions(fakeBright, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

        write(fakeHyprctl,
              "#!/bin/sh\n"
              "printf '%s\\n' \"$*\" >> '" + hLog.toUtf8() + "'\n"
              "if [ \"$1\" = \"monitors\" ]; then\n"
              "  echo '[{\"id\":0,\"name\":\"DP-1\",\"width\":3840,\"height\":2160,\"refreshRate\":60.0,\"x\":0,\"y\":0,\"scale\":1.5,\"transform\":0,\"focused\":true,\"disabled\":false,\"availableModes\":[\"3840x2160@60.00Hz\"]}]'\n"
              "  exit 0\n"
              "fi\n"
              "if [ \"$1\" = \"hyprsunset\" ] && [ $# -eq 2 ]; then\n"
              "  echo 4500\n"
              "  exit 0\n"
              "fi\n"
              "echo ok\n");
        QVERIFY(QFile::setPermissions(fakeHyprctl, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

        Backend backend(fakeHyprctl, dir.filePath("monitors.lua"), dir.filePath("profiles.json"), {}, fakeBright);
        QVERIFY(backend.refresh());
        QTRY_COMPARE(backend.selectedBrightness(), 68);
        QTRY_VERIFY(backend.nightLightAvailable());
        QCOMPARE(backend.nightLightTemp(), 4500);
        QVERIFY(backend.nightLightEnabled());

        backend.setSelectedBrightness(42);
        backend.setNightLightTemp(6500);
        QCOMPARE(backend.selectedBrightness(), 42);
        QVERIFY(!backend.nightLightEnabled());

        QTRY_VERIFY(readAll(bLog).contains("--monitor DP-1 42%"));
        QTRY_VERIFY(readAll(hLog).contains("hyprsunset temperature 6500"));

        backend.identifyMonitors();
        QVERIFY(backend.identifying());
        backend.stopIdentify();
        QVERIFY(!backend.identifying());
    }

    void themeFallsBackAndReadsAccentAndRounding() {
        QTemporaryDir dir;
        Theme fallback(dir.path());
        QCOMPARE(fallback.accent(), QString("#FFD60A"));
        QCOMPARE(fallback.accentForeground(), QString("black"));

        QDir(dir.path()).mkpath("theme");
        write(dir.path() + "/theme/colors.toml", "accent = \"#112233\"\n");

        const QString response = dir.filePath("response.json");
        const QString command = dir.filePath("hyprctl");
        write(command, "#!/bin/sh\ncat '" + response.toUtf8() + "'\n");
        QVERIFY(QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        write(response, "{\"int\":0}");

        Theme theme(dir.path(), nullptr, command);
        QCOMPARE(theme.accent(), QString("#112233"));
        QCOMPARE(theme.accentForeground(), QString("white"));
        QCOMPARE(theme.radius(), 0);
        write(response, "{\"int\":8}");
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFollowsLanguageAndPlurals() {
        QTemporaryDir dir;
        write(dir.path() + "/language", "ru\n");
        write(dir.path() + "/en.json", R"({"%n displays": {"one": "%n display", "other": "%n displays"}})");
        write(dir.path() + "/ru.json", R"({"Save": "Сохранить", "%n displays": {"one": "%n монитор", "few": "%n монитора", "many": "%n мониторов", "other": "%n мониторов"}})");

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("ru"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Сохранить"));
        QCOMPARE(translator.translate("Main", "%n displays", nullptr, 1), QString("%n монитор"));
        QCOMPARE(translator.translate("Main", "%n displays", nullptr, 2), QString("%n монитора"));
        QCOMPARE(translator.translate("Main", "%n displays", nullptr, 5), QString("%n мониторов"));
    }

private:
    static void write(const QString &path, const QByteArray &contents) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(contents), contents.size());
    }

    static QString readAll(const QString &path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    }
};

QTEST_MAIN(ScreensTests)
#include "screens_tests.moc"
