#include "backend.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>
#include <cmath>
#include <numeric>

namespace {

constexpr int kSnapThreshold = 28;
constexpr int kRevertDurationSeconds = 15;
constexpr int kMaxUndoDepth = 64;

long long gcdLong(long long a, long long b) {
    a = std::llabs(a);
    b = std::llabs(b);
    while (b != 0) {
        const long long t = a % b;
        a = b;
        b = t;
    }
    return a;
}

bool parseModeToken(const QString &token, ModeOption *out) {
    static const QRegularExpression re(R"(^(\d+)x(\d+)@([0-9]+(?:\.[0-9]+)?)(?:Hz)?$)");
    const auto match = re.match(token.trimmed());
    if (!match.hasMatch())
        return false;
    out->width = match.captured(1).toInt();
    out->height = match.captured(2).toInt();
    out->refreshRate = match.captured(3).toDouble();
    return out->width > 0 && out->height > 0 && out->refreshRate > 0.0;
}

void sortAndDeduplicateModes(QVector<ModeOption> &modes) {
    std::sort(modes.begin(), modes.end(), [](const ModeOption &a, const ModeOption &b) {
        const long long areaA = static_cast<long long>(a.width) * a.height;
        const long long areaB = static_cast<long long>(b.width) * b.height;
        if (areaA != areaB)
            return areaA > areaB;
        if (a.width != b.width)
            return a.width > b.width;
        return a.refreshRate > b.refreshRate;
    });
    QVector<ModeOption> unique;
    unique.reserve(modes.size());
    for (const auto &mode : modes) {
        bool duplicate = false;
        for (const auto &existing : unique) {
            if (existing.width == mode.width && existing.height == mode.height
                && std::fabs(existing.refreshRate - mode.refreshRate) < 0.05) {
                duplicate = true;
                break;
            }
        }
        if (!duplicate)
            unique.append(mode);
    }
    modes = unique;
}

QString extractOutputFromLuaLine(const QString &line) {
    QString code = line;
    const int commentPos = code.indexOf("--");
    if (commentPos >= 0)
        code = code.left(commentPos);
    static const QRegularExpression re(R"re(hl\.monitor\s*\(\s*\{[^}]*\boutput\s*=\s*"([^"]*)")re");
    const auto match = re.match(code);
    return match.hasMatch() ? match.captured(1) : QString();
}

bool isCatchAllMonitorLine(const QString &line) {
    QString code = line;
    const int commentPos = code.indexOf("--");
    if (commentPos >= 0)
        code = code.left(commentPos);
    static const QRegularExpression re(R"(^\s*hl\.monitor\s*\(\s*\{[^}]*\boutput\s*=\s*""[^}]*\}\s*\)\s*$)");
    return re.match(code).hasMatch();
}

} // namespace

bool ModeOption::operator==(const ModeOption &other) const {
    return width == other.width && height == other.height
           && std::fabs(refreshRate - other.refreshRate) < 0.05;
}

QString ModeOption::resolutionKey() const {
    return QString("%1x%2").arg(width).arg(height);
}

QString ModeOption::modeString() const {
    return QString("%1x%2@%3").arg(width).arg(height).arg(refreshRate, 0, 'f', 2);
}

bool MonitorState::operator==(const MonitorState &other) const {
    return name == other.name && width == other.width && height == other.height
           && std::fabs(refreshRate - other.refreshRate) < 0.05
           && x == other.x && y == other.y
           && std::fabs(scale - other.scale) < 0.0005
           && transform == other.transform
           && disabled == other.disabled
           && mirrorOf == other.mirrorOf
           && vrr == other.vrr
           && bitdepth == other.bitdepth;
}

int MonitorState::logicalWidth() const {
    const bool rotated = (transform % 2) == 1;
    const int base = rotated ? height : width;
    const double s = scale > 0.1 ? scale : 1.0;
    return qMax(1, static_cast<int>(std::llround(base / s)));
}

int MonitorState::logicalHeight() const {
    const bool rotated = (transform % 2) == 1;
    const int base = rotated ? width : height;
    const double s = scale > 0.1 ? scale : 1.0;
    return qMax(1, static_cast<int>(std::llround(base / s)));
}

QString MonitorState::modeString() const {
    return QString("%1x%2@%3").arg(width).arg(height).arg(refreshRate, 0, 'f', 2);
}

bool MonitorState::isInternal() const {
    static const QRegularExpression re(R"(^(eDP|LVDS|DSI)-)");
    return re.match(name).hasMatch();
}

Backend::Backend(const QString &hyprctlPath,
                 const QString &monitorsLuaPath,
                 const QString &profilesPath,
                 QObject *parent)
    : QObject(parent),
      m_hyprctlPath(hyprctlPath.isEmpty() ? QStandardPaths::findExecutable("hyprctl") : hyprctlPath),
      m_monitorsLuaPath(monitorsLuaPath.isEmpty() ? QDir::homePath() + "/.config/hypr/monitors.lua" : monitorsLuaPath),
      m_profilesPath(profilesPath.isEmpty() ? QDir::homePath() + "/.local/share/screens/profiles.json" : profilesPath) {
    m_revertTimer.setInterval(1000);
    connect(&m_revertTimer, &QTimer::timeout, this, [this] {
        if (!m_pendingRevert)
            return;
        --m_revertSecondsLeft;
        emit revertChanged();
        if (m_revertSecondsLeft <= 0)
            revertApplied();
    });
    reloadProfiles();
}

bool Backend::isSafeMonitorName(const QString &name) {
    static const QRegularExpression valid(R"(^[A-Za-z0-9._-]+$)");
    return valid.match(name).hasMatch();
}

// Hyprland only accepts scales where the mode divides into whole logical
// pixels in 1/120 increments, so valid scales are divisors of gcd(w*120, h*120).
double Backend::cleanScale(double requested, int width, int height) {
    if (!std::isfinite(requested) || requested <= 0.0 || width <= 0 || height <= 0)
        return 1.0;
    const double clamped = std::clamp(requested, 0.5, 4.0);
    const long long divisor = gcdLong(static_cast<long long>(width) * 120,
                                      static_cast<long long>(height) * 120);
    if (divisor <= 0)
        return 1.0;
    long long units = static_cast<long long>(std::llround(clamped * 120.0));
    units = std::clamp(units, 60LL, std::min(divisor, 480LL));
    long long up = units;
    while (up <= divisor && (divisor % up) != 0)
        ++up;
    long long down = units;
    while (down >= 60 && (divisor % down) != 0)
        --down;
    long long best = units;
    const bool upValid = (up <= divisor && (divisor % up) == 0);
    const bool downValid = (down >= 60 && (divisor % down) == 0);
    if (upValid && downValid)
        best = (up - units <= units - down) ? up : down;
    else if (upValid)
        best = up;
    else if (downValid)
        best = down;
    return static_cast<double>(best) / 120.0;
}

QVector<double> Backend::cleanScalePresets(int width, int height) {
    static const QVector<double> kTargets{1.0, 1.25, 1.5, 1.6, 1.75, 2.0, 2.5, 3.0};
    QVector<double> result;
    for (double target : kTargets) {
        const double effective = cleanScale(target, width, height);
        bool exists = false;
        for (double prev : result) {
            if (std::fabs(prev - effective) < 0.001) {
                exists = true;
                break;
            }
        }
        if (!exists)
            result.append(effective);
    }
    return result;
}

QString Backend::formatScale(double scale) {
    const double rounded = std::round(scale * 1000.0) / 1000.0;
    QString text = QString::number(rounded, 'f', 3);
    while (text.contains('.') && (text.endsWith('0') || text.endsWith('.')))
        text.chop(1);
    return text.isEmpty() ? QString("1") : text;
}

int Backend::computeGdkScale(const QVector<MonitorState> &monitors) {
    double minScale = -1.0;
    for (const auto &m : monitors) {
        if (m.disabled)
            continue;
        if (minScale < 0.0 || m.scale < minScale)
            minScale = m.scale;
    }
    if (minScale <= 0.0)
        return 1;
    return qMax(1, static_cast<int>(std::floor(minScale + 0.5)));
}

QVector<MonitorState> Backend::parseHyprctlMonitorsJson(const QByteArray &json, QString *errorOut) {
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isArray()) {
        if (errorOut)
            *errorOut = QObject::tr("Could not parse hyprctl monitor JSON: %1").arg(parseError.errorString());
        return {};
    }

    QVector<MonitorState> result;
    const QJsonArray array = doc.array();
    result.reserve(array.size());
    for (const auto &value : array) {
        if (!value.isObject())
            continue;
        const QJsonObject obj = value.toObject();
        MonitorState m;
        m.id = obj.value("id").toInt(-1);
        m.name = obj.value("name").toString();
        m.description = obj.value("description").toString();
        m.make = obj.value("make").toString();
        m.model = obj.value("model").toString();
        m.serial = obj.value("serial").toString();
        m.width = obj.value("width").toInt(1920);
        m.height = obj.value("height").toInt(1080);
        m.refreshRate = obj.value("refreshRate").toDouble(60.0);
        m.x = obj.value("x").toInt(0);
        m.y = obj.value("y").toInt(0);
        m.scale = obj.value("scale").toDouble(1.0);
        if (m.scale <= 0.1)
            m.scale = 1.0;
        m.transform = std::clamp(obj.value("transform").toInt(0), 0, 7);
        m.disabled = obj.value("disabled").toBool(false);
        m.focused = obj.value("focused").toBool(false);

        const QJsonValue mirrorVal = obj.value("mirrorOf");
        if (mirrorVal.isString()) {
            const QString mirror = mirrorVal.toString();
            if (!mirror.isEmpty() && mirror != "none")
                m.mirrorOf = mirror;
        }

        const QJsonValue vrrVal = obj.value("vrr");
        if (vrrVal.isBool())
            m.vrr = vrrVal.toBool() ? 1 : 0;
        else if (vrrVal.isDouble())
            m.vrr = std::clamp(vrrVal.toInt(0), 0, 2);

        const QString format = obj.value("currentFormat").toString();
        m.bitdepth = (format.contains("2101010") || format.contains("10")) ? 10 : 8;

        const QJsonArray rawModes = obj.value("availableModes").toArray();
        for (const auto &modeVal : rawModes) {
            ModeOption opt;
            if (parseModeToken(modeVal.toString(), &opt))
                m.availableModes.append(opt);
        }
        if (m.width > 0 && m.height > 0 && m.refreshRate > 0.0) {
            ModeOption current{m.width, m.height, m.refreshRate};
            m.availableModes.append(current);
        }
        sortAndDeduplicateModes(m.availableModes);
        if (m.width <= 0 || m.height <= 0) {
            if (!m.availableModes.isEmpty()) {
                m.width = m.availableModes.first().width;
                m.height = m.availableModes.first().height;
                m.refreshRate = m.availableModes.first().refreshRate;
            } else {
                m.width = 1920;
                m.height = 1080;
                m.refreshRate = 60.0;
            }
        }
        if (!m.name.isEmpty())
            result.append(m);
    }
    return result;
}

QString Backend::luaRuleForMonitor(const MonitorState &m) {
    if (!isSafeMonitorName(m.name))
        return {};
    if (m.disabled)
        return QString(R"(hl.monitor({ output = "%1", disabled = true }))").arg(m.name);

    QStringList fields;
    fields << QString(R"(output = "%1")").arg(m.name);
    fields << QString(R"(mode = "%1")").arg(m.modeString());
    if (!m.mirrorOf.isEmpty() && isSafeMonitorName(m.mirrorOf)) {
        fields << QStringLiteral(R"(position = "auto")");
        fields << QString("scale = %1").arg(formatScale(m.scale));
        fields << QString(R"(mirror = "%1")").arg(m.mirrorOf);
    } else {
        fields << QString(R"(position = "%1x%2")").arg(m.x).arg(m.y);
        fields << QString("scale = %1").arg(formatScale(m.scale));
    }
    if (m.transform != 0)
        fields << QString("transform = %1").arg(m.transform);
    if (m.vrr != 0)
        fields << QString("vrr = %1").arg(m.vrr);
    if (m.bitdepth == 10)
        fields << QStringLiteral("bitdepth = 10");

    return QString("hl.monitor({ %1 })").arg(fields.join(", "));
}

QString Backend::mergeMonitorsLua(const QString &existingContent, const QVector<MonitorState> &monitors) {
    QHash<QString, QString> rulesByOutput;
    QStringList orderedOutputs;
    for (const auto &m : monitors) {
        const QString rule = luaRuleForMonitor(m);
        if (rule.isEmpty())
            continue;
        rulesByOutput.insert(m.name, rule);
        orderedOutputs.append(m.name);
    }
    const int gdkScale = computeGdkScale(monitors);

    if (existingContent.trimmed().isEmpty()) {
        QStringList out;
        out << "-- Generated by Screens (Omarchy monitor manager)";
        out << "local omarchy_monitor_scale = \"auto\"";
        out << "hl.monitor({ output = \"\", mode = \"preferred\", position = \"auto\", scale = omarchy_monitor_scale })";
        out << "";
        for (const auto &name : orderedOutputs)
            out << rulesByOutput.value(name);
        out << "";
        out << QString("local omarchy_gdk_scale = %1").arg(gdkScale);
        out << QStringLiteral("hl.env(\"GDK_SCALE\", tostring(omarchy_gdk_scale))");
        return out.join("\n") + "\n";
    }

    QStringList lines = existingContent.split('\n');
    if (!lines.isEmpty() && lines.last().isEmpty())
        lines.removeLast();

    QSet<QString> replaced;
    int catchAllIndex = -1;
    bool updatedGdkVar = false;
    bool updatedGdkEnv = false;
    static const QRegularExpression gdkVarRe(R"(^(\s*local\s+omarchy_gdk_scale\s*=\s*).*$)");
    static const QRegularExpression gdkEnvRe(R"re(^(\s*hl\.env\(\s*"GDK_SCALE"\s*,\s*)"[^"]*"(\s*\).*)$)re");

    QStringList result;
    result.reserve(lines.size() + orderedOutputs.size());
    for (int i = 0; i < lines.size(); ++i) {
        QString line = lines.at(i);
        const QString output = extractOutputFromLuaLine(line);
        if (!output.isEmpty() && rulesByOutput.contains(output)) {
            if (!replaced.contains(output)) {
                result.append(rulesByOutput.value(output));
                replaced.insert(output);
            }
            // Drop duplicate rules for the same output to prevent conflicting specs.
            continue;
        }
        if (catchAllIndex < 0 && isCatchAllMonitorLine(line))
            catchAllIndex = result.size();

        if (gdkVarRe.match(line).hasMatch()) {
            line.replace(gdkVarRe, QString("\\1%1").arg(gdkScale));
            updatedGdkVar = true;
        } else if (gdkEnvRe.match(line).hasMatch()) {
            line.replace(gdkEnvRe, QString("\\1\"%1\"\\2").arg(gdkScale));
            updatedGdkEnv = true;
        }
        result.append(line);
    }

    QStringList toInsert;
    for (const auto &name : orderedOutputs) {
        if (!replaced.contains(name))
            toInsert.append(rulesByOutput.value(name));
    }
    if (!toInsert.isEmpty()) {
        int insertAt = catchAllIndex >= 0 ? catchAllIndex + 1 : result.size();
        for (const auto &rule : toInsert) {
            result.insert(insertAt, rule);
            ++insertAt;
        }
    }
    if (!updatedGdkVar && !updatedGdkEnv) {
        result << "" << QString("local omarchy_gdk_scale = %1").arg(gdkScale)
               << QStringLiteral("hl.env(\"GDK_SCALE\", tostring(omarchy_gdk_scale))");
    }

    return result.join("\n") + "\n";
}

bool Backend::runHyprctl(const QStringList &args, QByteArray *stdoutOut, QString *errorOut) const {
    if (m_hyprctlPath.isEmpty()) {
        if (errorOut)
            *errorOut = tr("hyprctl was not found in PATH.");
        return false;
    }
    QProcess proc;
    proc.start(m_hyprctlPath, args);
    if (!proc.waitForStarted(1500)) {
        if (errorOut)
            *errorOut = tr("Could not start hyprctl: %1").arg(proc.errorString());
        return false;
    }
    if (!proc.waitForFinished(4000)) {
        proc.kill();
        proc.waitForFinished(500);
        if (errorOut)
            *errorOut = tr("hyprctl timed out.");
        return false;
    }
    const QByteArray out = proc.readAllStandardOutput();
    const QByteArray err = proc.readAllStandardError();
    if (stdoutOut)
        *stdoutOut = out;
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        const QString detail = QString::fromUtf8(err.isEmpty() ? out : err).trimmed();
        if (errorOut)
            *errorOut = detail.isEmpty() ? tr("hyprctl exited with code %1.").arg(proc.exitCode()) : detail;
        return false;
    }
    return true;
}

bool Backend::refresh() {
    QByteArray output;
    QString err;
    if (!runHyprctl({"monitors", "all", "-j"}, &output, &err)) {
        m_hyprlandConnected = false;
        setError(tr("Could not read monitors from Hyprland: %1").arg(err));
        emit stateChanged();
        return false;
    }

    const QVector<MonitorState> parsed = parseHyprctlMonitorsJson(output, &err);
    if (!err.isEmpty()) {
        m_hyprlandConnected = false;
        setError(err);
        emit stateChanged();
        return false;
    }

    m_hyprlandConnected = true;
    m_demoMode = false;
    m_applied = parsed;
    m_draft = parsed;
    m_undoStack.clear();
    m_redoStack.clear();
    m_snapGuides.clear();
    clearFeedback();

    int nextSelected = 0;
    for (int i = 0; i < m_draft.size(); ++i) {
        if (m_draft.at(i).focused) {
            nextSelected = i;
            break;
        }
    }
    m_selectedIndex = m_draft.isEmpty() ? -1 : nextSelected;
    emit stateChanged();
    emit selectionChanged();
    emit snapGuidesChanged();
    return true;
}

void Backend::loadDemoMonitors() {
    MonitorState primary;
    primary.id = 0;
    primary.name = "DP-1";
    primary.description = "Studio 27U 4K";
    primary.make = "Acme";
    primary.model = "Studio 27U";
    primary.serial = "ACME-0042";
    primary.width = 3840;
    primary.height = 2160;
    primary.refreshRate = 160.00;
    primary.x = 0;
    primary.y = 0;
    primary.scale = 1.5;
    primary.transform = 0;
    primary.focused = true;
    primary.vrr = 2;
    primary.bitdepth = 10;
    primary.availableModes = {
        {3840, 2160, 160.00}, {3840, 2160, 120.00}, {3840, 2160, 60.00},
        {2560, 1440, 160.00}, {2560, 1440, 120.00}, {1920, 1080, 60.00}
    };

    MonitorState vertical;
    vertical.id = 1;
    vertical.name = "HDMI-A-1";
    vertical.description = "Dell U2723QE";
    vertical.make = "Dell";
    vertical.model = "U2723QE";
    vertical.serial = "DU27-9910";
    vertical.width = 2560;
    vertical.height = 1440;
    vertical.refreshRate = 120.00;
    vertical.x = 2560;
    vertical.y = -240;
    vertical.scale = 1.25;
    vertical.transform = 1;
    vertical.availableModes = {
        {2560, 1440, 120.00}, {2560, 1440, 60.00}, {1920, 1080, 60.00}
    };

    MonitorState laptop;
    laptop.id = 2;
    laptop.name = "eDP-1";
    laptop.description = "Built-in Display";
    laptop.make = "BOE";
    laptop.model = "NV140QUM";
    laptop.width = 1920;
    laptop.height = 1200;
    laptop.refreshRate = 60.00;
    laptop.x = -1536;
    laptop.y = 480;
    laptop.scale = 1.25;
    laptop.availableModes = {
        {1920, 1200, 60.00}, {1920, 1080, 60.00}
    };

    m_demoMode = true;
    m_hyprlandConnected = false;
    m_applied = {primary, vertical, laptop};
    m_draft = m_applied;
    m_undoStack.clear();
    m_redoStack.clear();
    m_selectedIndex = 0;
    m_snapGuides.clear();
    clearFeedback();
    emit stateChanged();
    emit selectionChanged();
    emit snapGuidesChanged();
}

void Backend::selectMonitor(int index) {
    if (m_draft.isEmpty()) {
        if (m_selectedIndex != -1) {
            m_selectedIndex = -1;
            emit selectionChanged();
            emit stateChanged();
        }
        return;
    }
    const int clamped = std::clamp(index, 0, static_cast<int>(m_draft.size()) - 1);
    if (clamped != m_selectedIndex) {
        m_selectedIndex = clamped;
        emit selectionChanged();
        emit stateChanged();
    }
}

void Backend::selectNextMonitor() {
    if (m_draft.isEmpty())
        return;
    selectMonitor((m_selectedIndex + 1) % m_draft.size());
}

void Backend::selectPreviousMonitor() {
    if (m_draft.isEmpty())
        return;
    selectMonitor((m_selectedIndex - 1 + m_draft.size()) % m_draft.size());
}

bool Backend::dirty() const {
    return m_draft != m_applied;
}

int Backend::enabledCount() const {
    int count = 0;
    for (const auto &m : m_draft) {
        if (!m.disabled)
            ++count;
    }
    return count;
}

QVariantMap Backend::monitorToVariant(const MonitorState &m, int index) const {
    QStringList resolutions;
    QVariantMap ratesByResolution;
    for (const auto &mode : m.availableModes) {
        const QString key = mode.resolutionKey();
        if (!resolutions.contains(key))
            resolutions.append(key);
        QVariantList rates = ratesByResolution.value(key).toList();
        rates.append(mode.refreshRate);
        ratesByResolution.insert(key, rates);
    }

    QVariantList scales;
    for (double s : cleanScalePresets(m.width, m.height))
        scales.append(s);

    QVariantList mirrorTargets;
    for (const auto &other : m_draft) {
        if (other.name != m.name && !other.disabled && other.mirrorOf.isEmpty())
            mirrorTargets.append(other.name);
    }

    QVariantMap map;
    map.insert("index", index);
    map.insert("id", m.id);
    map.insert("name", m.name);
    map.insert("description", m.description.isEmpty() ? m.name : m.description);
    map.insert("make", m.make);
    map.insert("model", m.model);
    map.insert("serial", m.serial);
    map.insert("width", m.width);
    map.insert("height", m.height);
    map.insert("refreshRate", m.refreshRate);
    map.insert("modeString", m.modeString());
    map.insert("resolutionKey", QString("%1x%2").arg(m.width).arg(m.height));
    map.insert("x", m.x);
    map.insert("y", m.y);
    map.insert("scale", m.scale);
    map.insert("scaleLabel", formatScale(m.scale));
    map.insert("logicalWidth", m.logicalWidth());
    map.insert("logicalHeight", m.logicalHeight());
    map.insert("transform", m.transform);
    map.insert("disabled", m.disabled);
    map.insert("focused", m.focused);
    map.insert("mirrorOf", m.mirrorOf);
    map.insert("vrr", m.vrr);
    map.insert("bitdepth", m.bitdepth);
    map.insert("isInternal", m.isInternal());
    map.insert("resolutions", resolutions);
    map.insert("ratesByResolution", ratesByResolution);
    map.insert("cleanScales", scales);
    map.insert("mirrorTargets", mirrorTargets);
    return map;
}

QVariantList Backend::monitors() const {
    QVariantList list;
    list.reserve(m_draft.size());
    for (int i = 0; i < m_draft.size(); ++i)
        list.append(monitorToVariant(m_draft.at(i), i));
    return list;
}

QVariantMap Backend::selectedMonitor() const {
    if (m_selectedIndex < 0 || m_selectedIndex >= m_draft.size())
        return {};
    return monitorToVariant(m_draft.at(m_selectedIndex), m_selectedIndex);
}

QPair<int, int> Backend::snapPosition(int index, int rawX, int rawY, QVariantList *guidesOut) const {
    const auto &self = m_draft.at(index);
    const int w = self.logicalWidth();
    const int h = self.logicalHeight();

    int bestX = rawX;
    int bestDx = kSnapThreshold + 1;
    int guideX = 0;
    bool hasGuideX = false;

    int bestY = rawY;
    int bestDy = kSnapThreshold + 1;
    int guideY = 0;
    bool hasGuideY = false;

    auto tryX = [&](int candidateX, int lineX) {
        const int dist = std::abs(candidateX - rawX);
        if (dist < bestDx) {
            bestDx = dist;
            bestX = candidateX;
            guideX = lineX;
            hasGuideX = true;
        }
    };
    auto tryY = [&](int candidateY, int lineY) {
        const int dist = std::abs(candidateY - rawY);
        if (dist < bestDy) {
            bestDy = dist;
            bestY = candidateY;
            guideY = lineY;
            hasGuideY = true;
        }
    };

    for (int i = 0; i < m_draft.size(); ++i) {
        if (i == index || m_draft.at(i).disabled)
            continue;
        const auto &o = m_draft.at(i);
        const int ow = o.logicalWidth();
        const int oh = o.logicalHeight();

        // Horizontal snapping: touching edges + left/right/center alignment.
        tryX(o.x - w, o.x);
        tryX(o.x + ow, o.x + ow);
        tryX(o.x, o.x);
        tryX(o.x + ow - w, o.x + ow);
        tryX(o.x + (ow - w) / 2, o.x + ow / 2);

        // Vertical snapping: touching edges + top/bottom/center alignment.
        tryY(o.y - h, o.y);
        tryY(o.y + oh, o.y + oh);
        tryY(o.y, o.y);
        tryY(o.y + oh - h, o.y + oh);
        tryY(o.y + (oh - h) / 2, o.y + oh / 2);
    }

    if (guidesOut) {
        guidesOut->clear();
        if (hasGuideX) {
            QVariantMap g;
            g.insert("orientation", "vertical");
            g.insert("position", guideX);
            guidesOut->append(g);
        }
        if (hasGuideY) {
            QVariantMap g;
            g.insert("orientation", "horizontal");
            g.insert("position", guideY);
            guidesOut->append(g);
        }
    }
    return {bestX, bestY};
}

QVariantMap Backend::moveMonitor(int index, int x, int y, bool snap, bool recordUndo) {
    QVariantMap out;
    if (index < 0 || index >= m_draft.size())
        return out;

    QVariantList guides;
    int finalX = x;
    int finalY = y;
    if (snap) {
        const auto snapped = snapPosition(index, x, y, &guides);
        finalX = snapped.first;
        finalY = snapped.second;
    }

    if (recordUndo && (m_draft[index].x != finalX || m_draft[index].y != finalY))
        pushUndoSnapshot(m_draft);

    m_draft[index].x = finalX;
    m_draft[index].y = finalY;
    m_snapGuides = recordUndo ? QVariantList{} : guides;

    emit snapGuidesChanged();
    emit stateChanged();

    out.insert("x", finalX);
    out.insert("y", finalY);
    return out;
}

void Backend::commitDrag(int index, int startX, int startY) {
    if (index < 0 || index >= m_draft.size())
        return;
    if (m_draft[index].x != startX || m_draft[index].y != startY) {
        QVector<MonitorState> before = m_draft;
        before[index].x = startX;
        before[index].y = startY;
        pushUndoSnapshot(before);
    }
    clearSnapGuides();
    emit stateChanged();
}

void Backend::clearSnapGuides() {
    if (!m_snapGuides.isEmpty()) {
        m_snapGuides.clear();
        emit snapGuidesChanged();
    }
}

void Backend::nudgeSelected(int dx, int dy) {
    if (m_selectedIndex < 0 || m_selectedIndex >= m_draft.size())
        return;
    if (m_draft[m_selectedIndex].disabled)
        return;
    moveMonitor(m_selectedIndex, m_draft[m_selectedIndex].x + dx, m_draft[m_selectedIndex].y + dy, false, true);
}

void Backend::setMonitorMode(int index, int width, int height, double refreshRate) {
    if (index < 0 || index >= m_draft.size() || width <= 0 || height <= 0 || refreshRate <= 0.0)
        return;
    auto &m = m_draft[index];
    if (m.width == width && m.height == height && std::fabs(m.refreshRate - refreshRate) < 0.05)
        return;
    pushUndoSnapshot(m_draft);
    m.width = width;
    m.height = height;
    m.refreshRate = refreshRate;
    m.scale = cleanScale(m.scale, width, height);
    clearFeedback();
    emit stateChanged();
}

void Backend::setMonitorScale(int index, double scale) {
    if (index < 0 || index >= m_draft.size() || !std::isfinite(scale) || scale <= 0.0)
        return;
    auto &m = m_draft[index];
    const double cleaned = cleanScale(scale, m.width, m.height);
    if (std::fabs(m.scale - cleaned) < 0.0005)
        return;
    pushUndoSnapshot(m_draft);
    m.scale = cleaned;
    clearFeedback();
    emit stateChanged();
}

void Backend::setMonitorTransform(int index, int transform) {
    if (index < 0 || index >= m_draft.size())
        return;
    const int clamped = std::clamp(transform, 0, 7);
    if (m_draft[index].transform == clamped)
        return;
    pushUndoSnapshot(m_draft);
    m_draft[index].transform = clamped;
    clearFeedback();
    emit stateChanged();
}

void Backend::setMonitorDisabled(int index, bool disabled) {
    if (index < 0 || index >= m_draft.size())
        return;
    if (m_draft[index].disabled == disabled)
        return;
    if (disabled && enabledCount() <= 1) {
        setError(tr("Cannot disable the last active display."));
        return;
    }
    pushUndoSnapshot(m_draft);
    m_draft[index].disabled = disabled;
    if (disabled) {
        const QString name = m_draft[index].name;
        m_draft[index].mirrorOf.clear();
        for (auto &other : m_draft) {
            if (other.mirrorOf == name)
                other.mirrorOf.clear();
        }
    }
    clearFeedback();
    emit stateChanged();
}

void Backend::setMonitorMirror(int index, const QString &targetName) {
    if (index < 0 || index >= m_draft.size())
        return;
    const QString cleaned = targetName.trimmed();
    if (cleaned == m_draft[index].mirrorOf)
        return;
    if (!cleaned.isEmpty()) {
        if (cleaned == m_draft[index].name || !isSafeMonitorName(cleaned))
            return;
        bool validTarget = false;
        for (const auto &other : m_draft) {
            if (other.name == cleaned && !other.disabled && other.mirrorOf.isEmpty()) {
                validTarget = true;
                break;
            }
        }
        if (!validTarget)
            return;
    }
    pushUndoSnapshot(m_draft);
    m_draft[index].mirrorOf = cleaned;
    clearFeedback();
    emit stateChanged();
}

void Backend::setMonitorVrr(int index, int vrr) {
    if (index < 0 || index >= m_draft.size())
        return;
    const int clamped = std::clamp(vrr, 0, 2);
    if (m_draft[index].vrr == clamped)
        return;
    pushUndoSnapshot(m_draft);
    m_draft[index].vrr = clamped;
    clearFeedback();
    emit stateChanged();
}

void Backend::setMonitorBitdepth(int index, int bitdepth) {
    if (index < 0 || index >= m_draft.size())
        return;
    const int normalized = (bitdepth == 10) ? 10 : 8;
    if (m_draft[index].bitdepth == normalized)
        return;
    pushUndoSnapshot(m_draft);
    m_draft[index].bitdepth = normalized;
    clearFeedback();
    emit stateChanged();
}

void Backend::alignRow() {
    QVector<int> active;
    for (int i = 0; i < m_draft.size(); ++i)
        if (!m_draft.at(i).disabled)
            active.append(i);
    if (active.size() < 2)
        return;
    pushUndoSnapshot(m_draft);
    std::sort(active.begin(), active.end(), [&](int a, int b) { return m_draft.at(a).x < m_draft.at(b).x; });
    int cursorX = 0;
    const int baseHeight = m_draft.at(active.first()).logicalHeight();
    for (int idx : active) {
        m_draft[idx].x = cursorX;
        m_draft[idx].y = (baseHeight - m_draft.at(idx).logicalHeight()) / 2;
        cursorX += m_draft.at(idx).logicalWidth();
    }
    normalizeOrigin();
}

void Backend::alignColumn() {
    QVector<int> active;
    for (int i = 0; i < m_draft.size(); ++i)
        if (!m_draft.at(i).disabled)
            active.append(i);
    if (active.size() < 2)
        return;
    pushUndoSnapshot(m_draft);
    std::sort(active.begin(), active.end(), [&](int a, int b) { return m_draft.at(a).y < m_draft.at(b).y; });
    int cursorY = 0;
    const int baseWidth = m_draft.at(active.first()).logicalWidth();
    for (int idx : active) {
        m_draft[idx].x = (baseWidth - m_draft.at(idx).logicalWidth()) / 2;
        m_draft[idx].y = cursorY;
        cursorY += m_draft.at(idx).logicalHeight();
    }
    normalizeOrigin();
}

void Backend::alignTops() {
    int refY = 0;
    bool hasRef = false;
    for (const auto &m : m_draft) {
        if (!m.disabled && (!hasRef || m.y < refY)) {
            refY = m.y;
            hasRef = true;
        }
    }
    if (!hasRef)
        return;
    pushUndoSnapshot(m_draft);
    for (auto &m : m_draft)
        if (!m.disabled)
            m.y = refY;
    emit stateChanged();
}

void Backend::alignCenters() {
    if (m_selectedIndex < 0 || m_selectedIndex >= m_draft.size())
        return;
    const auto &anchor = m_draft.at(m_selectedIndex);
    const int centerY = anchor.y + anchor.logicalHeight() / 2;
    pushUndoSnapshot(m_draft);
    for (auto &m : m_draft) {
        if (!m.disabled)
            m.y = centerY - m.logicalHeight() / 2;
    }
    emit stateChanged();
}

void Backend::alignBottoms() {
    int bottom = 0;
    bool hasRef = false;
    for (const auto &m : m_draft) {
        if (!m.disabled) {
            const int b = m.y + m.logicalHeight();
            if (!hasRef || b > bottom) {
                bottom = b;
                hasRef = true;
            }
        }
    }
    if (!hasRef)
        return;
    pushUndoSnapshot(m_draft);
    for (auto &m : m_draft)
        if (!m.disabled)
            m.y = bottom - m.logicalHeight();
    emit stateChanged();
}

void Backend::normalizeOrigin() {
    int minX = 0;
    int minY = 0;
    bool hasActive = false;
    for (const auto &m : m_draft) {
        if (m.disabled)
            continue;
        if (!hasActive) {
            minX = m.x;
            minY = m.y;
            hasActive = true;
        } else {
            minX = qMin(minX, m.x);
            minY = qMin(minY, m.y);
        }
    }
    if (!hasActive || (minX == 0 && minY == 0)) {
        emit stateChanged();
        return;
    }
    // Avoid double-pushing when called at the end of alignRow/alignColumn.
    if (m_undoStack.isEmpty() || m_undoStack.last() != m_draft)
        pushUndoSnapshot(m_draft);
    for (auto &m : m_draft) {
        if (!m.disabled) {
            m.x -= minX;
            m.y -= minY;
        }
    }
    emit stateChanged();
}

void Backend::pushUndoSnapshot(const QVector<MonitorState> &snapshot) {
    m_undoStack.append(snapshot);
    if (m_undoStack.size() > kMaxUndoDepth)
        m_undoStack.removeFirst();
    m_redoStack.clear();
}

void Backend::undo() {
    if (m_undoStack.isEmpty())
        return;
    m_redoStack.append(m_draft);
    m_draft = m_undoStack.takeLast();
    clearFeedback();
    emit stateChanged();
}

void Backend::redo() {
    if (m_redoStack.isEmpty())
        return;
    m_undoStack.append(m_draft);
    m_draft = m_redoStack.takeLast();
    clearFeedback();
    emit stateChanged();
}

void Backend::resetDraft() {
    if (!dirty())
        return;
    pushUndoSnapshot(m_draft);
    m_draft = m_applied;
    clearFeedback();
    emit stateChanged();
}

bool Backend::applyMonitorStates(const QVector<MonitorState> &states, QString *errorOut) const {
    if (states.isEmpty()) {
        if (errorOut)
            *errorOut = tr("No displays to apply.");
        return false;
    }

    QStringList evalStatements;
    for (const auto &m : states) {
        if (!isSafeMonitorName(m.name)) {
            if (errorOut)
                *errorOut = tr("Refusing unsafe display name: %1").arg(m.name);
            return false;
        }
        if (m.disabled) {
            evalStatements << QString(R"(hl.monitor({ output = "%1", disabled = true }))").arg(m.name);
        } else {
            QString rule = luaRuleForMonitor(m);
            // Explicitly re-enable outputs that may currently be disabled.
            rule.replace(QString(R"(output = "%1", )").arg(m.name),
                         QString(R"(output = "%1", disabled = false, )").arg(m.name));
            evalStatements << rule;
        }
    }

    const QString script = evalStatements.join("; ");
    QByteArray out;
    if (!runHyprctl({"eval", script}, &out, errorOut))
        return false;
    return true;
}

bool Backend::applyLive() {
    if (m_draft.isEmpty())
        return false;
    if (m_demoMode && !m_hyprlandConnected) {
        m_rollbackSnapshot = m_applied;
        m_applied = m_draft;
        m_snapGuides.clear();
        m_pendingRevert = true;
        m_revertSecondsLeft = kRevertDurationSeconds;
        m_revertTimer.start();
        setStatus(tr("Demo layout applied (preview mode)."));
        emit snapGuidesChanged();
        emit stateChanged();
        emit revertChanged();
        return true;
    }

    QString err;
    const QVector<MonitorState> previous = m_applied;
    if (!applyMonitorStates(m_draft, &err)) {
        setError(tr("Failed to apply display layout: %1").arg(err));
        return false;
    }

    m_rollbackSnapshot = previous;
    m_applied = m_draft;
    m_snapGuides.clear();
    m_pendingRevert = true;
    m_revertSecondsLeft = kRevertDurationSeconds;
    m_revertTimer.start();
    setStatus(tr("Layout applied. Confirm within %1s or previous settings will be restored.")
                  .arg(kRevertDurationSeconds));
    emit stateChanged();
    emit revertChanged();
    return true;
}

void Backend::confirmApplied() {
    if (!m_pendingRevert)
        return;
    m_revertTimer.stop();
    m_pendingRevert = false;
    m_revertSecondsLeft = 0;
    m_rollbackSnapshot.clear();
    setStatus(tr("Display settings kept."));
    emit revertChanged();
}

bool Backend::revertApplied() {
    m_revertTimer.stop();
    const bool hadPending = m_pendingRevert;
    m_pendingRevert = false;
    m_revertSecondsLeft = 0;

    if (!hadPending || m_rollbackSnapshot.isEmpty()) {
        emit revertChanged();
        return false;
    }

    if (!m_demoMode || m_hyprlandConnected) {
        QString err;
        if (!applyMonitorStates(m_rollbackSnapshot, &err)) {
            setError(tr("Failed to revert display settings: %1").arg(err));
            emit revertChanged();
            return false;
        }
    }
    m_applied = m_rollbackSnapshot;
    m_draft = m_rollbackSnapshot;
    m_rollbackSnapshot.clear();
    setStatus(tr("Reverted to previous display layout."));
    emit stateChanged();
    emit revertChanged();
    return true;
}

QString Backend::generatedLuaPreview() const {
    QFile existing(m_monitorsLuaPath);
    QString content;
    if (existing.open(QIODevice::ReadOnly))
        content = QString::fromUtf8(existing.readAll());
    return mergeMonitorsLua(content, m_draft);
}

bool Backend::saveToConfig() {
    if (m_draft.isEmpty()) {
        setError(tr("No displays to save."));
        return false;
    }

    QFileInfo targetInfo(m_monitorsLuaPath);
    const QString realTarget = targetInfo.exists() ? targetInfo.canonicalFilePath() : m_monitorsLuaPath;
    QDir().mkpath(QFileInfo(realTarget).absolutePath());

    QString existingContent;
    QFile existing(realTarget);
    if (existing.exists() && existing.open(QIODevice::ReadOnly)) {
        existingContent = QString::fromUtf8(existing.readAll());
        existing.close();
    }

    const QString merged = mergeMonitorsLua(existingContent, m_draft);
    QSaveFile out(realTarget);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        setError(tr("Could not open %1 for writing: %2").arg(realTarget, out.errorString()));
        return false;
    }
    if (out.write(merged.toUtf8()) < 0 || !out.commit()) {
        setError(tr("Could not write %1: %2").arg(realTarget, out.errorString()));
        return false;
    }

    if (m_pendingRevert)
        confirmApplied();

    setStatus(tr("Saved to %1").arg(m_monitorsLuaPath));
    emit stateChanged();
    return true;
}

void Backend::identifyMonitors() {
    if (m_draft.isEmpty())
        return;
    QStringList names;
    for (const auto &m : m_draft) {
        if (!m.disabled)
            names << QString("%1 (%2x%3 @ %4x)").arg(m.name).arg(m.width).arg(m.height).arg(formatScale(m.scale));
    }
    if (m_hyprlandConnected) {
        QByteArray out;
        QString err;
        runHyprctl({"notify", "1", "3500", "rgb(FFD60A)", names.join("  |  ")}, &out, &err);
    }
    setStatus(tr("Active displays: %1").arg(names.join(", ")));
}

void Backend::clearFeedback() {
    if (m_errorMessage.isEmpty() && m_statusMessage.isEmpty())
        return;
    m_errorMessage.clear();
    m_statusMessage.clear();
    emit feedbackChanged();
}

void Backend::setError(const QString &message) {
    m_errorMessage = message;
    m_statusMessage.clear();
    emit feedbackChanged();
}

void Backend::setStatus(const QString &message) {
    m_statusMessage = message;
    m_errorMessage.clear();
    emit feedbackChanged();
}

void Backend::reloadProfiles() {
    m_profiles.clear();
    QFile file(m_profilesPath);
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isArray())
        return;
    for (const auto &val : doc.array()) {
        if (val.isObject())
            m_profiles.append(val.toObject().toVariantMap());
    }
    emit profilesChanged();
}

bool Backend::writeProfilesFile() const {
    QDir().mkpath(QFileInfo(m_profilesPath).absolutePath());
    QJsonArray arr;
    for (const auto &item : m_profiles)
        arr.append(QJsonObject::fromVariantMap(item.toMap()));
    QSaveFile file(m_profilesPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    if (file.write(QJsonDocument(arr).toJson(QJsonDocument::Indented)) < 0)
        return false;
    return file.commit();
}

bool Backend::saveProfile(const QString &name) {
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty() || m_draft.isEmpty()) {
        setError(tr("Enter a profile name first."));
        return false;
    }

    QVariantList monitorsList;
    for (const auto &m : m_draft) {
        QVariantMap entry;
        entry.insert("name", m.name);
        entry.insert("width", m.width);
        entry.insert("height", m.height);
        entry.insert("refreshRate", m.refreshRate);
        entry.insert("x", m.x);
        entry.insert("y", m.y);
        entry.insert("scale", m.scale);
        entry.insert("transform", m.transform);
        entry.insert("disabled", m.disabled);
        entry.insert("mirrorOf", m.mirrorOf);
        entry.insert("vrr", m.vrr);
        entry.insert("bitdepth", m.bitdepth);
        monitorsList.append(entry);
    }

    QVariantMap profile;
    profile.insert("name", trimmed);
    profile.insert("monitors", monitorsList);

    bool updated = false;
    for (int i = 0; i < m_profiles.size(); ++i) {
        if (m_profiles.at(i).toMap().value("name").toString() == trimmed) {
            m_profiles[i] = profile;
            updated = true;
            break;
        }
    }
    if (!updated)
        m_profiles.append(profile);

    if (!writeProfilesFile()) {
        setError(tr("Could not save profiles to %1").arg(m_profilesPath));
        return false;
    }
    setStatus(tr("Saved profile \"%1\".").arg(trimmed));
    emit profilesChanged();
    return true;
}

bool Backend::loadProfile(const QString &name) {
    QVariantMap found;
    for (const auto &item : m_profiles) {
        const QVariantMap map = item.toMap();
        if (map.value("name").toString() == name) {
            found = map;
            break;
        }
    }
    if (found.isEmpty()) {
        setError(tr("Profile \"%1\" not found.").arg(name));
        return false;
    }

    const QVariantList savedMonitors = found.value("monitors").toList();
    QHash<QString, QVariantMap> byName;
    for (const auto &entry : savedMonitors) {
        const QVariantMap m = entry.toMap();
        byName.insert(m.value("name").toString(), m);
    }

    pushUndoSnapshot(m_draft);
    int matched = 0;
    for (auto &m : m_draft) {
        if (!byName.contains(m.name))
            continue;
        const QVariantMap saved = byName.value(m.name);
        m.width = saved.value("width", m.width).toInt();
        m.height = saved.value("height", m.height).toInt();
        m.refreshRate = saved.value("refreshRate", m.refreshRate).toDouble();
        m.x = saved.value("x", m.x).toInt();
        m.y = saved.value("y", m.y).toInt();
        m.scale = cleanScale(saved.value("scale", m.scale).toDouble(), m.width, m.height);
        m.transform = std::clamp(saved.value("transform", m.transform).toInt(), 0, 7);
        m.disabled = saved.value("disabled", m.disabled).toBool();
        m.mirrorOf = saved.value("mirrorOf").toString();
        m.vrr = std::clamp(saved.value("vrr", m.vrr).toInt(), 0, 2);
        m.bitdepth = saved.value("bitdepth", m.bitdepth).toInt() == 10 ? 10 : 8;
        ++matched;
    }

    if (matched == 0) {
        m_undoStack.removeLast();
        setError(tr("None of the displays in profile \"%1\" are currently connected.").arg(name));
        return false;
    }
    if (enabledCount() == 0 && !m_draft.isEmpty())
        m_draft[0].disabled = false;

    setStatus(tr("Loaded profile \"%1\" (%2 displays matched).").arg(name).arg(matched));
    emit stateChanged();
    return true;
}

bool Backend::deleteProfile(const QString &name) {
    for (int i = 0; i < m_profiles.size(); ++i) {
        if (m_profiles.at(i).toMap().value("name").toString() == name) {
            m_profiles.removeAt(i);
            if (!writeProfilesFile()) {
                setError(tr("Could not update profiles file."));
                return false;
            }
            setStatus(tr("Deleted profile \"%1\".").arg(name));
            emit profilesChanged();
            return true;
        }
    }
    return false;
}

QJsonArray Backend::toJsonArray() const {
    QJsonArray arr;
    for (int i = 0; i < m_draft.size(); ++i)
        arr.append(QJsonObject::fromVariantMap(monitorToVariant(m_draft.at(i), i)));
    return arr;
}
