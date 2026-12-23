#pragma once

#include <QJsonArray>
#include <QObject>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

struct ModeOption {
    int width = 0;
    int height = 0;
    double refreshRate = 60.0;

    bool operator==(const ModeOption &other) const;
    QString resolutionKey() const;
    QString modeString() const;
};

struct MonitorState {
    int id = -1;
    QString name;
    QString description;
    QString make;
    QString model;
    QString serial;
    int width = 1920;
    int height = 1080;
    double refreshRate = 60.0;
    int x = 0;
    int y = 0;
    double scale = 1.0;
    int transform = 0;
    bool disabled = false;
    bool focused = false;
    QString mirrorOf;
    int vrr = 0;
    int bitdepth = 8;
    QVector<ModeOption> availableModes;

    bool operator==(const MonitorState &other) const;
    int logicalWidth() const;
    int logicalHeight() const;
    QString modeString() const;
    bool isInternal() const;
};

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList monitors READ monitors NOTIFY stateChanged)
    Q_PROPERTY(int selectedIndex READ selectedIndex WRITE selectMonitor NOTIFY selectionChanged)
    Q_PROPERTY(QVariantMap selectedMonitor READ selectedMonitor NOTIFY stateChanged)
    Q_PROPERTY(QVariantList snapGuides READ snapGuides NOTIFY snapGuidesChanged)
    Q_PROPERTY(bool dirty READ dirty NOTIFY stateChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY stateChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY stateChanged)
    Q_PROPERTY(bool pendingRevert READ pendingRevert NOTIFY revertChanged)
    Q_PROPERTY(int revertSecondsLeft READ revertSecondsLeft NOTIFY revertChanged)
    Q_PROPERTY(bool hyprlandConnected READ hyprlandConnected NOTIFY stateChanged)
    Q_PROPERTY(bool demoMode READ demoMode NOTIFY stateChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY feedbackChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY feedbackChanged)
    Q_PROPERTY(QString monitorsLuaPath READ monitorsLuaPath NOTIFY stateChanged)
    Q_PROPERTY(QString generatedLuaPreview READ generatedLuaPreview NOTIFY stateChanged)
    Q_PROPERTY(QVariantList profiles READ profiles NOTIFY profilesChanged)
    Q_PROPERTY(int enabledCount READ enabledCount NOTIFY stateChanged)

public:
    explicit Backend(const QString &hyprctlPath = {},
                     const QString &monitorsLuaPath = {},
                     const QString &profilesPath = {},
                     QObject *parent = nullptr);

    QVariantList monitors() const;
    int selectedIndex() const { return m_selectedIndex; }
    QVariantMap selectedMonitor() const;
    QVariantList snapGuides() const { return m_snapGuides; }
    bool dirty() const;
    bool canUndo() const { return !m_undoStack.isEmpty(); }
    bool canRedo() const { return !m_redoStack.isEmpty(); }
    bool pendingRevert() const { return m_pendingRevert; }
    int revertSecondsLeft() const { return m_revertSecondsLeft; }
    bool hyprlandConnected() const { return m_hyprlandConnected; }
    bool demoMode() const { return m_demoMode; }
    QString errorMessage() const { return m_errorMessage; }
    QString statusMessage() const { return m_statusMessage; }
    QString monitorsLuaPath() const { return m_monitorsLuaPath; }
    QString generatedLuaPreview() const;
    QVariantList profiles() const { return m_profiles; }
    int enabledCount() const;

    Q_INVOKABLE bool refresh();
    Q_INVOKABLE void loadDemoMonitors();
    Q_INVOKABLE void selectMonitor(int index);
    Q_INVOKABLE void selectNextMonitor();
    Q_INVOKABLE void selectPreviousMonitor();

    Q_INVOKABLE QVariantMap moveMonitor(int index, int x, int y, bool snap = true, bool recordUndo = false);
    Q_INVOKABLE void commitDrag(int index, int startX, int startY);
    Q_INVOKABLE void clearSnapGuides();
    Q_INVOKABLE void nudgeSelected(int dx, int dy);

    Q_INVOKABLE void setMonitorMode(int index, int width, int height, double refreshRate);
    Q_INVOKABLE void setMonitorScale(int index, double scale);
    Q_INVOKABLE void setMonitorTransform(int index, int transform);
    Q_INVOKABLE void setMonitorDisabled(int index, bool disabled);
    Q_INVOKABLE void setMonitorMirror(int index, const QString &targetName);
    Q_INVOKABLE void setMonitorVrr(int index, int vrr);
    Q_INVOKABLE void setMonitorBitdepth(int index, int bitdepth);

    Q_INVOKABLE void alignRow();
    Q_INVOKABLE void alignColumn();
    Q_INVOKABLE void alignTops();
    Q_INVOKABLE void alignCenters();
    Q_INVOKABLE void alignBottoms();
    Q_INVOKABLE void normalizeOrigin();

    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void resetDraft();

    Q_INVOKABLE bool applyLive();
    Q_INVOKABLE void confirmApplied();
    Q_INVOKABLE bool revertApplied();
    Q_INVOKABLE bool saveToConfig();
    Q_INVOKABLE void identifyMonitors();
    Q_INVOKABLE void clearFeedback();

    Q_INVOKABLE bool saveProfile(const QString &name);
    Q_INVOKABLE bool loadProfile(const QString &name);
    Q_INVOKABLE bool deleteProfile(const QString &name);

    // Pure helpers exposed for CLI and unit tests.
    static bool isSafeMonitorName(const QString &name);
    static double cleanScale(double requested, int width, int height);
    static QVector<double> cleanScalePresets(int width, int height);
    static QString formatScale(double scale);
    static int computeGdkScale(const QVector<MonitorState> &monitors);
    static QVector<MonitorState> parseHyprctlMonitorsJson(const QByteArray &json, QString *errorOut = nullptr);
    static QString luaRuleForMonitor(const MonitorState &m);
    static QString mergeMonitorsLua(const QString &existingContent, const QVector<MonitorState> &monitors);
    QJsonArray toJsonArray() const;

signals:
    void stateChanged();
    void selectionChanged();
    void snapGuidesChanged();
    void revertChanged();
    void feedbackChanged();
    void profilesChanged();

private:
    bool runHyprctl(const QStringList &args, QByteArray *stdoutOut, QString *errorOut) const;
    bool applyMonitorStates(const QVector<MonitorState> &states, QString *errorOut) const;
    void pushUndoSnapshot(const QVector<MonitorState> &snapshot);
    void setError(const QString &message);
    void setStatus(const QString &message);
    void reloadProfiles();
    bool writeProfilesFile() const;
    QVariantMap monitorToVariant(const MonitorState &m, int index) const;
    QPair<int, int> snapPosition(int index, int rawX, int rawY, QVariantList *guidesOut) const;

    QString m_hyprctlPath;
    QString m_monitorsLuaPath;
    QString m_profilesPath;

    QVector<MonitorState> m_applied;
    QVector<MonitorState> m_draft;
    QVector<MonitorState> m_rollbackSnapshot;
    QVector<QVector<MonitorState>> m_undoStack;
    QVector<QVector<MonitorState>> m_redoStack;

    int m_selectedIndex = -1;
    QVariantList m_snapGuides;
    bool m_hyprlandConnected = false;
    bool m_demoMode = false;
    bool m_pendingRevert = false;
    int m_revertSecondsLeft = 0;
    QTimer m_revertTimer;

    QString m_errorMessage;
    QString m_statusMessage;
    QVariantList m_profiles;
};
