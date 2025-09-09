#include <QCoreApplication>
#include <QSysInfo>
#include <QProcess>
#include <QFile>
#include <QTextStream>
#include <QStorageInfo>
#include <QDateTime>
#include <QProcessEnvironment>
#include <QStringList>
#include <QDebug>

static QString readFileFirstLine(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return {};
    QTextStream in(&f);
    QString line = in.readLine();
    f.close();
    return line.trimmed();
}

static QString osReleasePrettyName() {
    // Try /etc/os-release first (Linux)
    QFile f("/etc/os-release");
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream in(&f);
        while (!in.atEnd()) {
            QString ln = in.readLine();
            if (ln.startsWith("PRETTY_NAME=")) {
                QString val = ln.section('=', 1).trimmed();
                if ((val.startsWith('"') && val.endsWith('"')) || (val.startsWith('\'') && val.endsWith('\'')))
                    val = val.mid(1, val.length()-2);
                return val;
            }
        }
    }
    // fallback to QSysInfo
    QString pretty = QSysInfo::prettyProductName();
    if (!pretty.isEmpty()) return pretty;
    return QSysInfo::productType() + " " + QSysInfo::productVersion();
}

static QString kernelVersion() {
    QProcess p;
    p.start("uname", QStringList() << "-r");
    p.waitForFinished(500);
    QString out = QString::fromLocal8Bit(p.readAllStandardOutput()).trimmed();
    if (!out.isEmpty()) return out;
    return QSysInfo::kernelVersion();
}

static QString uptimeHuman() {
    QFile f("/proc/uptime");
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream in(&f);
        QString line = in.readLine();
        bool ok=false;
        double seconds = line.split(' ').first().toDouble(&ok);
        f.close();
        if (ok) {
            int s = int(seconds);
            int days = s / 86400; s %= 86400;
            int hrs = s / 3600; s %= 3600;
            int mins = s / 60;
            QStringList parts;
            if (days) parts << QString("%1d").arg(days);
            if (hrs) parts << QString("%1h").arg(hrs);
            parts << QString("%1m").arg(mins);
            return parts.join(' ');
        }
    }
    // fallback: empty
    return QStringLiteral("n/a");
}

static QString cpuInfo() {
    QFile f("/proc/cpuinfo");
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream in(&f);
        QString model;
        int cores = 0;
        while (!in.atEnd()) {
            QString ln = in.readLine();
            if (ln.startsWith("model name") && model.isEmpty()) {
                model = ln.section(':', 1).trimmed();
            }
            if (ln.startsWith("processor")) cores++;
        }
        f.close();
        if (!model.isEmpty()) {
            if (cores > 0) return QString("%1 (%2 cores)").arg(model).arg(cores);
            return model;
        }
    }
    // fallback: use lscpu
    QProcess p;
    p.start("lscpu");
    p.waitForFinished(300);
    QString out = QString::fromLocal8Bit(p.readAllStandardOutput());
    QString model;
    int cores = 0;
    for (const QString &line : out.split('\n')) {
        if (line.startsWith("Model name:")) model = line.section(':',1).trimmed();
        if (line.startsWith("CPU(s):")) cores = line.section(':',1).trimmed().toInt();
    }
    if (!model.isEmpty()) return QString("%1 (%2 cores)").arg(model).arg(cores);
    return QStringLiteral("n/a");
}

static QString memoryInfo() {
    QFile f("/proc/meminfo");
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream in(&f);
        qint64 memTotalKB = 0;
        qint64 memFreeKB = 0;
        qint64 memAvailKB = 0;
        f.close();
        if (memTotalKB > 0) {
            qint64 totalMB = memTotalKB / 1024;
            qint64 availMB = memAvailKB / 1024;
            qint64 usedMB = totalMB - availMB;
            return QString("%1 MB / %2 MB").arg(usedMB).arg(totalMB);
        }
    }
    return QStringLiteral("n/a");
}

static QString gpuInfo() {
    // Try lspci -nnk | grep -i vga -A2 or lspci | grep -i vga
    QProcess p;
    p.start("lspci", QStringList() << "-nnk");
    p.waitForFinished(400);
    QString out = QString::fromLocal8Bit(p.readAllStandardOutput());
    QStringList lines = out.split('\n');
    for (int i=0;i<lines.size();++i) {
        QString ln = lines[i];
        if (ln.contains(" VGA ") || ln.contains("3D controller")) {
            // try to extract device name
            QString dev = ln.section(':', 2).trimmed();
            if (dev.isEmpty()) dev = ln.trimmed();
            return dev;
        }
    }
    // fallback to glxinfo (if installed)
    p.start("glxinfo", QStringList() << "-B");
    p.waitForFinished(400);
    out = QString::fromLocal8Bit(p.readAllStandardOutput());
    for (const QString &line : out.split('\n')) {
        if (line.startsWith("Device:")) return line.section(':',1).trimmed();
    }
    return QStringLiteral("n/a");
}

static QString diskInfo() {
    QStorageInfo root = QStorageInfo::root();
    if (root.isValid()) {
        qint64 total = root.bytesTotal() / (1024*1024);
        qint64 free = root.bytesAvailable() / (1024*1024);
        qint64 used = total - free;
        return QString("%1 MB / %2 MB").arg(used).arg(total);
    }
    return QStringLiteral("n/a");
}

int main(int argc, char *argv[])
{
    QCoreApplication a(argc, argv);
    QTextStream out(stdout);

    // Basic header (NixOS logo)
    out << "          ▗▄▄▄       ▗▄▄▄▄    ▄▄▄▖\n";
    out << "          ▜███▙       ▜███▙  ▟███▛\n";
    out << "           ▜███▙       ▜███▙▟███▛\n";
    out << "            ▜███▙       ▜██████▛\n";
    out << "     ▟█████████████████▙ ▜████▛     ▟▙\n";
    out << "    ▟███████████████████▙ ▜███▙    ▟██▙\n";
    out << "           ▄▄▄▄▖           ▜███▙  ▟███▛\n";
    out << "          ▟███▛             ▜██▛ ▟███▛\n";
    out << "         ▟███▛               ▜▛ ▟███▛\n";
    out << "▟███████████▛                  ▟██████████▙\n";
    out << "▜██████████▛                  ▟███████████▛\n";
    out << "      ▟███▛ ▟▙               ▟███▛\n";
    out << "     ▟███▛ ▟██▙             ▟███▛\n";
    out << "    ▟███▛  ▜███▙           ▝▀▀▀▀\n";
    out << "    ▜██▛    ▜███▙ ▜██████████████████▛\n";
    out << "     ▜▛     ▟████▙ ▜████████████████▛\n";
    out << "           ▟██████▙       ▜███▙\n";
    out << "          ▟███▛▜███▙       ▜███▙\n";
    out << "         ▟███▛  ▜███▙       ▜███▙\n";
    out << "         ▝▀▀▀    ▀▀▀▀▘       ▀▀▀▘\n\n";


    QString user = QString::fromLocal8Bit(qgetenv("USER"));
    QString os = osReleasePrettyName();
    QString kernel = kernelVersion();
    QString uptime = uptimeHuman();
    QString cpu = cpuInfo();
    QString mem = memoryInfo();
    QString gpu = gpuInfo();
    QString disk = diskInfo();
    QString shell = QString::fromLocal8Bit(qgetenv("SHELL"));
    if (shell.isEmpty()) shell = "n/a";
    QString time = QDateTime::currentDateTime().toString(Qt::ISODate);

    out << "OS:      " << os << "\n";
    out << "Kernel:  " << kernel << "\n";
    out << "Uptime:  " << uptime << "\n";
    out << "CPU:     " << cpu << "\n";
    out << "Memory:  " << mem << "\n";
    out << "GPU:     " << gpu << "\n";
    out << "Disk(/): " << disk << "\n";
    out << "Shell:   " << shell << "\n";
    out << "Time:    " << time << "\n";

    out.flush();
    return 0;
}
